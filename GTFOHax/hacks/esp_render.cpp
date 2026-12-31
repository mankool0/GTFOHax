#include "esp_render.h"
#include "globals.h"
#include "hacks/aimbot.h"
#include "hacks/enemy.h"
#include "hacks/esp.h"
#include "hacks/grouping.h"
#include "hacks/label_layout.h"
#include "i18n/i18n.h"
#include "utils/math.h"
#include <helpers.h>
#include <algorithm>
#include <cmath>
#include <functional>
#include <iterator>
#include <limits>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// Everything the ESP shows goes through one list. Collect* add what is in range and in front of the camera, in the
// order it is drawn in, without what the zone filter hides. FindFocus, GroupEntries, ApplyDetail and ArrangeLabels
// decide how much of it is shown and where, and Draw draws it.
namespace
{
    struct EnemyDetails
    {
        Enemy::EnemyInfo* info = nullptr;
        const ESP::AgentESPSection* section = nullptr;
        ESP::EnemyParts parts;
        app::eEnemyType__Enum type = app::eEnemyType__Enum::Standard;
        float health = 0.0f;
        float healthMax = 0.0f;
        ImVec2 boxMin, boxMax;
        bool hasBox = false; // without bones, both corners are the position of the head
        bool highlighted = false; // as the aimbot's target
    };

    struct Line
    {
        std::string text;
        ImU32 color;
    };

    struct Entry
    {
        enum class Kind
        {
            Enemy,
            Item,
        };

        Kind kind = Kind::Item;
        const void* id = nullptr; // the game's object, to recognize it in the next frame
        std::string name;
        std::string shortName;
        std::string note; // shown below the name
        float distance = 0.0f;
        app::Vector3 position;
        bool inFront = true; // of the camera. What isn't only counts for its group.
        ImVec2 screenPos;
        ImU32 color = 0;
        ImU32 outlineColor = 0;
        ESP::Importance importance = ESP::Importance::Normal;
        bool awake = false;
        int rank = 0;         // which label gets the space
        bool aimedAt = false; // closest to the crosshair
        bool locked = false;  // the aimbot's target
        bool outside = false; // the area of the zone filter
        EnemyDetails enemy;   // only for enemies

        bool isGroup = false;   // the label of a group, its members are in the list too
        bool grouped = false;   // a member of a group that is shown as one
        bool ungrouped = false; // a member of a group that is aimed at, so all of them are shown again

        bool dot = false;
        float opacity = 1.0f;
        float textSize = 0.0f;

        // The texts, from top to bottom. The upper ones end at the top of an enemy's box, the lower ones start at its
        // bottom. Items only have lower ones.
        std::vector<Line> upperLines;
        std::vector<Line> lowerLines;
        // With arranged labels, all of them are at labelPos instead
        bool arranged = false;
        bool labelVisible = true;
        ImVec2 labelPos;
        ImVec2 labelSize;
        float labelOffset = 0.0f; // how far it was moved down
    };

    using Entries = std::vector<Entry>;

    // What is used for this frame. While everything is revealed, it's not the same as the user's settings.
    ESP::Declutter declutter;
    bool revealAll = false;

    void UpdateSettings()
    {
        declutter = ESP::declutter;
        revealAll = ESP::revealAll;
        if (!revealAll)
            return;
        declutter.enemyZones.enabled = declutter.itemZones.enabled = false;
        declutter.itemDots = declutter.fade = declutter.limitLabels = false;
        // Labels that don't fit leave at least a dot
        declutter.moveLabels = declutter.hiddenDots = true;
    }

    // ---- Items

    bool IsInRange(const ESP::WorldESPItem& settings, float distance)
    {
        return settings.enabled && (revealAll || distance <= settings.renderDistance);
    }

    // Returns false if it isn't shown at all
    bool ApplyZoneFilter(const ESP::ZoneFilter& filter, const Rooms::Location& location, bool isExempt, bool& outside)
    {
        outside = !isExempt && filter.IsOutside(location);
        return !outside || filter.outside != ESP::ZoneFilter::Outside::Hide;
    }

    struct Place
    {
        app::Vector3 position;
        bool inFront;
        ImVec2 screenPos;
        bool outside = false; // the area of the zone filter
    };

    // Returns false if nothing can be shown there. Objects without a position are at the origin.
    bool GetPlace(const app::Vector3& position, Place& place)
    {
        if (position.x == 0.0f && position.y == 0.0f && position.z == 0.0f)
            return false;
        place.position = position;
        place.inFront = Math::WorldToScreen(position, place.screenPos);
        return place.inFront || declutter.itemGroups.enabled;
    }

    // Whether it's shown with these settings
    bool IsShown(const ESP::WorldESPItem& settings, float distance, const Rooms::Location& location, Place& place)
    {
        return IsInRange(settings, distance) && ApplyZoneFilter(declutter.itemZones, location, settings.importance == ESP::Importance::High, place.outside);
    }

    Entry& AddItem(Entries& entries, const void* id, const ESP::WorldESPItem& settings, const Place& place, float distance, std::string name)
    {
        Entry& entry = entries.emplace_back();
        entry.id = id;
        entry.name = std::move(name);
        entry.distance = distance;
        entry.position = place.position;
        entry.inFront = place.inFront;
        entry.screenPos = place.screenPos;
        entry.color = ImGui::GetColorU32(settings.renderColor);
        entry.outlineColor = ImGui::GetColorU32(settings.outlineColor);
        entry.outside = place.outside;
        entry.importance = settings.importance;
        return entry;
    }

    // Without a code, the item's name is used to find its settings. The terminal key is the name players see on
    // terminals, if it has one.
    template <typename T>
    void AddPickup(Entries& entries, const T& item, std::string code = "", const std::string& terminalKey = "")
    {
        if (!item.pickupItem || item.state.status != app::ePickupItemStatus__Enum::PlacedInLevel)
            return;

        Place place;
        if (!GetPlace(item.state.placement.position, place))
            return;

        std::string name = il2cppi_to_string(item.pickupItem->fields.item->fields._PublicName_k__BackingField);
        if (name == "NEONATE HSU")
            name = "NEONATE_HSU";
        else if (name == "GLP Hormone mk 2")
            name = "GLP Hormone";

        if (code.empty())
            code = name;
        if (code == "BACKUP_DATA_CUBE")
            code = "DATA_CUBE";

        const auto settings = ESP::espItemsMap.find(code);
        if (settings == ESP::espItemsMap.end())
        {
            static std::set<std::string> reported;
            if (reported.insert(name).second)
                il2cppi_log_write("ERROR: " + name + " does not exist in espItemsMap. Please report this.");
#ifdef _DEBUG
            AddItem(entries, item.pickupItem, ESP::WorldESPItem(), place, item.distance, name);
#endif
            return;
        }

        if (!IsShown(*settings->second, item.distance, item.location, place))
            return;

        if (code == "Partial Decoder" || code == "Personnel ID")
            name = code;
        else if (!terminalKey.empty())
            name = terminalKey;
        Entry& entry = AddItem(entries, item.pickupItem, *settings->second, place, item.distance, std::move(name));
        // The number on a key says which door it's for; for all others, what it is matters more
        if (code != "KEYCARD" && code != "BULKHEAD_KEY")
            if (const auto known = ESP::espItems.find(code); known != ESP::espItems.end())
                entry.shortName = known->second;
    }

    // getName is only called if the object is shown
    template <typename F>
    Entry* AddObject(Entries& entries, const void* id, const ESP::WorldESPItem& settings, const app::Vector3& position, float distance,
        const Rooms::Location& location, F getName)
    {
        Place place;
        if (!GetPlace(position, place) || !IsShown(settings, distance, location, place))
            return nullptr;
        return &AddItem(entries, id, settings, place, distance, getName());
    }

    const char* GetArtifactCode(app::ArtifactCategory__Enum category)
    {
        switch (category)
        {
        case app::ArtifactCategory__Enum::Common: return "artifact_muted";
        case app::ArtifactCategory__Enum::Uncommon: return "artifact_bold";
        case app::ArtifactCategory__Enum::Rare: return "artifact_aggressive";
        default: return nullptr;
        }
    }

    void CollectItems(Entries& entries)
    {
        {
            std::lock_guard lock(G::worldItemsMtx);
            for (const auto& item : ESP::worldItems)
                AddPickup(entries, item);
        }
        {
            std::lock_guard lock(G::worldResourcePackMtx);
            for (const auto& item : ESP::worldResourcePacks)
                AddPickup(entries, item, "", il2cppi_to_string(item.resourceItem->fields.m_itemKey));
        }
        {
            std::lock_guard lock(G::worldArtifMtx);
            for (const auto& item : ESP::worldArtifacts)
                if (const char* code = GetArtifactCode(item.artifactItem->fields.m_artifactCategory))
                    AddPickup(entries, item, code, ESP::espItems[code]);
        }
        {
            std::lock_guard lock(G::worldTerminalsMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["Terminal"];
            for (const auto& item : ESP::worldTerminals)
            {
                const auto& terminal = item.terminalItem->fields;
                Entry* entry = AddObject(entries, item.terminalItem, settings, terminal.m_position, item.distance, item.location,
                    [&] { return il2cppi_to_string(terminal._ItemKey_k__BackingField); });
                if (entry && terminal._IsPasswordProtected_k__BackingField)
                    entry->note = std::string(I18N::T("ingame_password")) + ": " + il2cppi_to_string(terminal.m_password);
            }
        }
        {
            std::lock_guard lock(G::worldKeyMtx);
            for (const auto& item : ESP::worldKeys)
            {
                const auto& key = item.keyItem->fields.m_keyItem->fields;
                const std::string name = il2cppi_to_string(key.m_keyName);
                AddPickup(entries, item, name.find("KEY_") != std::string::npos ? "KEYCARD" : name, name + "_" + std::to_string(key.m_keyNum));
            }
        }
        {
            std::lock_guard lock(G::worldGenericMtx);
            for (const auto& item : ESP::worldGenerics)
            {
                const auto& generic = item.genericItem->fields;
                const bool isPersonnelId = generic.m_type == app::eSmallGenericPickupType__Enum::Personnel_Id;
                if (isPersonnelId || generic.m_type == app::eSmallGenericPickupType__Enum::Generic)
                    AddPickup(entries, item, isPersonnelId ? "Personnel ID" : "", il2cppi_to_string(generic.m_itemKey));
            }
        }
        {
            std::lock_guard lock(G::worldCarryMtx);
            for (const auto& item : ESP::worldCarryItems)
                AddPickup(entries, item, "", il2cppi_to_string(item.carryItem->fields.m_itemKey));
        }
        {
            std::lock_guard lock(G::worldHSUMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["HSU"];
            for (const auto& item : ESP::worldHSUItems)
                if (item.hsuItem->fields.m_isWardenObjective)
                    AddObject(entries, item.hsuItem, settings, item.position, item.distance, item.location, [&] { return il2cppi_to_string(item.hsuItem->fields.m_itemKey); });
        }
        {
            std::lock_guard lock(G::worldBulkheadMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["Bulkhead"];
            for (const auto& item : ESP::worldBulkheadDCs)
                AddObject(entries, item.bulkheadDC, settings, item.position, item.distance, item.location, [&] { return il2cppi_to_string(item.bulkheadDC->fields.m_itemKey); });
        }
    }

    // ---- Enemies

    bool GetBoneScreenPosition(Enemy::EnemyInfo& info, int bone, ImVec2& screenPos)
    {
        if (!info.screenPositionsValid[bone])
        {
            if (!Math::WorldToScreen(info.bones[bone].position, info.screenPositions[bone]))
                return false;
            info.screenPositionsValid[bone] = true;
        }
        screenPos = info.screenPositions[bone];
        return true;
    }

    // Around all bones that are in front of the camera
    bool GetBox(Enemy::EnemyInfo& info, ImVec2& boxMin, ImVec2& boxMax)
    {
        constexpr float FAR_AWAY = (std::numeric_limits<float>::max)();
        boxMin = ImVec2(FAR_AWAY, FAR_AWAY);
        boxMax = ImVec2(-FAR_AWAY, -FAR_AWAY);
        bool hasBox = false;
        for (int i = 0; i < 64; i++)
        {
            ImVec2 pos;
            if (!info.hasBone[i] || !GetBoneScreenPosition(info, i, pos))
                continue;
            boxMin = ImVec2((std::min)(boxMin.x, pos.x), (std::min)(boxMin.y, pos.y));
            boxMax = ImVec2((std::max)(boxMax.x, pos.x), (std::max)(boxMax.y, pos.y));
            hasBox = true;
        }
        return hasBox;
    }

    // "Striker_Hibernate_GeneratedPrefab..." -> "Striker Hibernate"
    std::string GetEnemyName(const Enemy::EnemyInfo& info)
    {
        std::string name = info.enemyObjectName;
        const size_t suffix = name.find("GeneratedPrefab");
        if (suffix != std::string::npos)
        {
            name.erase(suffix);
            std::replace(name.begin(), name.end(), '_', ' ');
            name.erase(name.find_last_not_of(' ') + 1);
        }
        return name;
    }

    // "Striker Big Hibernate" -> "Striker Big". The last word is what it was doing when it spawned.
    std::string GetShortEnemyName(const std::string& name)
    {
        for (const std::string word : { " Hibernate", " Wave", " Patrol" })
            if (name.size() > word.size() && name.ends_with(word))
                return name.substr(0, name.size() - word.size());
        return name;
    }

    ESP::Importance GetEnemyImportance(const Enemy::EnemyInfo& info, app::eEnemyType__Enum type)
    {
        const ESP::Declutter& settings = declutter;
        const size_t index = (size_t)type;
        const bool isImportant = (index < settings.importantEnemies.size() && settings.importantEnemies[index]) || (settings.importantScouts && info.isScout);
        return isImportant ? ESP::Importance::High : ESP::Importance::Normal;
    }

    bool IsAwake(const app::EnemyAgent__Fields& agent)
    {
        return agent.AI && (agent.AI->fields._.m_mode == app::AgentMode__Enum::Agressive || agent.AI->fields._.m_mode == app::AgentMode__Enum::Patrolling);
    }

    void AddEnemy(Entries& entries, Enemy::EnemyInfo& info)
    {
        const ESP::AgentESPSection& section = info.visible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;
        if (!info.enemyAgent->fields.m_alive || !section.show || (info.distance > section.renderDistance && !revealAll))
            return;

        const Enemy::Bone* head = info.useFallback ? &info.fallbackBone : info.getBone(app::HumanBodyBones__Enum::Head);
        if (!head)
            return;
        ImVec2 headPos;
        const bool inFront = Math::WorldToScreen(head->position, headPos);
        if (!inFront && !declutter.enemyGroups.enabled)
            return;

        const app::eEnemyType__Enum type = info.enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField;
        const bool locked = Aimbot::settings.toggleKey.isToggled() && Aimbot::IsLockedTarget(info.enemyAgent);
        const bool awake = IsAwake(info.enemyAgent->fields);
        const ESP::Importance importance = GetEnemyImportance(info, type);
        const bool inAnyZone = locked || importance == ESP::Importance::High || (awake && declutter.awakeInAnyZone);
        bool outside;
        if (!ApplyZoneFilter(declutter.enemyZones, info.location, inAnyZone, outside))
            return;

        Entry& entry = entries.emplace_back();
        entry.kind = Entry::Kind::Enemy;
        entry.id = info.enemyAgent;
        entry.name = GetEnemyName(info);
        entry.shortName = GetShortEnemyName(entry.name);
        entry.distance = info.distance;
        entry.position = head->position;
        entry.inFront = inFront;
        entry.screenPos = headPos;
        entry.color = ImGui::GetColorU32(section.textColor);
        entry.outlineColor = ImGui::GetColorU32(section.textOutlineColor);

        EnemyDetails& enemy = entry.enemy;
        enemy.info = &info;
        enemy.section = &section;
        enemy.type = type;
        const auto* damage = reinterpret_cast<app::Dam_SyncedDamageBase*>(info.enemyAgent->fields.Damage);
        enemy.health = damage->fields._Health_k__BackingField;
        enemy.healthMax = damage->fields._HealthMax_k__BackingField;
        enemy.boxMin = enemy.boxMax = headPos;
        enemy.hasBox = inFront && !info.useFallback && GetBox(info, enemy.boxMin, enemy.boxMax);
        entry.importance = importance;
        entry.awake = awake;
        entry.locked = locked;
        entry.outside = outside;
        enemy.highlighted = entry.locked && Aimbot::settings.targetHighlight;
    }

    void CollectEnemies(Entries& entries, const Enemy::EnemyVec& enemies)
    {
        // The closest one is drawn last, on top of the others
        static std::vector<Enemy::EnemyInfo*> sorted;
        sorted.clear();
        for (const auto& enemy : enemies)
            sorted.push_back(enemy.get());
        std::sort(sorted.begin(), sorted.end(), [](const Enemy::EnemyInfo* lhs, const Enemy::EnemyInfo* rhs) { return lhs->distance > rhs->distance; });

        for (Enemy::EnemyInfo* enemy : sorted)
            AddEnemy(entries, *enemy);
    }

    // ---- Deciding what is shown

    constexpr float DOT_RADIUS = 3.0f;

    ImU32 Fade(ImU32 color, float opacity)
    {
        if (opacity >= 1.0f)
            return color;
        const ImU32 alpha = (ImU32)(((color >> IM_COL32_A_SHIFT) & 0xFF) * opacity + 0.5f);
        return (color & ~IM_COL32_A_MASK) | (alpha << IM_COL32_A_SHIFT);
    }

    ImU32 Fade(const ImVec4& color, float opacity)
    {
        return Fade(ImGui::GetColorU32(color), opacity);
    }

    // Outlines are more transparent than what they are around. The copies of a text that make up its outline are on top
    // of each other, so with the same opacity, only a dark smudge would be left of it.
    template <typename T>
    ImU32 FadeOutline(const T& color, float opacity)
    {
        return Fade(color, opacity * opacity);
    }

    // Finds what is closest to the crosshair
    void FindFocus(Entries& entries)
    {
        static const void* previous = nullptr;

        const ImVec2 center(G::screenWidth / 2.0f, G::screenHeight / 2.0f);
        const float radius = declutter.focusRadius / 100.0f * G::screenHeight;
        float bestDistance = radius;
        Entry* best = nullptr;
        for (Entry& entry : entries)
        {
            if (!entry.inFront)
                continue;
            const bool isEnemy = entry.kind == Entry::Kind::Enemy;
            const ImVec2& min = isEnemy ? entry.enemy.boxMin : entry.screenPos;
            const ImVec2& max = isEnemy ? entry.enemy.boxMax : entry.screenPos;
            const float x = (std::max)({ min.x - center.x, center.x - max.x, 0.0f });
            const float y = (std::max)({ min.y - center.y, center.y - max.y, 0.0f });
            float distance = std::sqrt(x * x + y * y);
            // Another one has to be clearly closer, or two of them would take turns
            if (entry.id == previous)
                distance *= 0.8f;
            // What is outside the zone filter's area only counts if nothing else is there
            const bool isPreferred = best && entry.outside != best->outside;
            if (distance >= radius || (isPreferred && entry.outside))
                continue;
            if (isPreferred || distance < bestDistance || (best && distance == bestDistance && entry.distance < best->distance))
            {
                bestDistance = distance;
                best = &entry;
            }
        }
        if (best)
            best->aimedAt = true;
        previous = best ? best->id : nullptr;
    }

    bool IsRevealed(const Entry& entry)
    {
        return declutter.focus && (entry.aimedAt || entry.locked);
    }

    const ESP::ZoneFilter& GetZoneFilter(const Entry& entry)
    {
        return entry.kind == Entry::Kind::Enemy ? declutter.enemyZones : declutter.itemZones;
    }

    // Whether the zone filter leaves nothing else of it
    bool IsOnlyDot(const Entry& entry)
    {
        return entry.outside && GetZoneFilter(entry).outside == ESP::ZoneFilter::Outside::Dots && !IsRevealed(entry);
    }

    // What is shown of an enemy, unless it's revealed. Little is enough outside the zone filter's area.
    ESP::EnemyParts GetParts(const Entry& entry, const ESP::AgentESPSection& section)
    {
        ESP::EnemyParts parts = entry.outside && section.detailByDistance ? section.farParts : section.PartsAt(entry.distance);
        if (revealAll) // far ones aren't only dots
        {
            parts.name |= section.nearParts.name;
            parts.distance |= section.nearParts.distance;
        }
        return parts;
    }

    const char* GetEnemyTypeText(app::eEnemyType__Enum type)
    {
        switch (type)
        {
        case app::eEnemyType__Enum::Weakling: return I18N::T("ingame_weakling");
        case app::eEnemyType__Enum::Standard: return I18N::T("ingame_standard");
        case app::eEnemyType__Enum::Special: return I18N::T("ingame_special");
        case app::eEnemyType__Enum::MiniBoss: return I18N::T("ingame_miniboss");
        case app::eEnemyType__Enum::Boss: return I18N::T("ingame_boss");
        default: return "";
        }
    }

    std::string DistanceText(float distance)
    {
        return std::to_string(llround(distance)) + "m";
    }

    // Whether an enemy can be seen without its label
    bool ShowsBody(const Entry& entry)
    {
        const ESP::EnemyParts& parts = entry.enemy.parts;
        return entry.kind == Entry::Kind::Enemy && entry.enemy.hasBox && (parts.box || parts.healthBar || parts.skeleton);
    }

    void AddItemLines(Entry& entry)
    {
        const bool useShortName = declutter.shortItemLabels && !IsRevealed(entry) && !entry.shortName.empty();
        std::string text = useShortName ? entry.shortName : entry.name;
        text += declutter.shortItemLabels ? " " + DistanceText(entry.distance) : " [" + DistanceText(entry.distance) + "]";
        if (!entry.note.empty())
            text += "\n" + entry.note;
        entry.lowerLines.push_back({ std::move(text), entry.color });
    }

    void AddEnemyLines(Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const ESP::EnemyParts& parts = enemy.parts;
        if (enemy.highlighted && Aimbot::settings.targetHighlightMarker)
            entry.upperLines.push_back({ std::string("[") + I18N::T("esp_locked") + "]", ImGui::GetColorU32(Aimbot::settings.targetHighlightColor) });

        const std::string health = std::to_string(llround(enemy.health));
        if (!declutter.shortEnemyLabels)
        {
            if (parts.name)
                entry.upperLines.push_back({ entry.name, entry.color });
            if (parts.type)
                entry.upperLines.push_back({ GetEnemyTypeText(enemy.type), entry.color });
            if (parts.distance)
                entry.lowerLines.push_back({ "[" + DistanceText(entry.distance) + "]", entry.color });
            if (parts.health)
                entry.lowerLines.push_back({ std::string(I18N::T("ingame_hp")) + ": " + health, entry.color });
            return;
        }

        auto addLine = [&entry](const std::string& first, const std::string& second) {
            if (!first.empty() || !second.empty())
                entry.upperLines.push_back({ first + (first.empty() || second.empty() ? "" : " ") + second, entry.color });
        };
        addLine(parts.name ? (IsRevealed(entry) ? entry.name : entry.shortName) : "", parts.distance ? DistanceText(entry.distance) : "");
        addLine(parts.type ? GetEnemyTypeText(enemy.type) : "", parts.health ? health + " " + I18N::T("ingame_hp") : "");
    }

    // ---- Groups

    const std::string& GetGroupName(const Entry& entry)
    {
        return entry.shortName.empty() ? entry.name : entry.shortName;
    }

    bool CanBeGrouped(const Entry& entry, const ESP::GroupSettings& settings)
    {
        if (entry.importance == ESP::Importance::High || !entry.note.empty() || IsOnlyDot(entry))
            return false;
        if (entry.kind == Entry::Kind::Item)
            return true;
        const ESP::EnemyParts parts = GetParts(entry, *entry.enemy.section);
        return entry.enemy.section->showInfo && (parts.name || parts.distance);
    }

    // "6x Striker, Shooter [70m]" or "Ammo Pack x2, MediPack [18m]". The most important ones are first.
    std::vector<std::string> GetGroupText(const std::vector<const Entry*>& members, float distance)
    {
        struct Type
        {
            const std::string* name;
            int count;
            ESP::Importance importance;
        };
        const bool isEnemy = members.front()->kind == Entry::Kind::Enemy;
        bool showName = !isEnemy, showDistance = !isEnemy;
        std::vector<Type> types;
        for (const Entry* member : members)
        {
            const std::string& name = GetGroupName(*member);
            auto type = std::find_if(types.begin(), types.end(), [&](const Type& type) { return *type.name == name; });
            if (type == types.end())
                type = types.insert(type, { &name, 0, member->importance });
            type->count++;
            type->importance = (std::max)(type->importance, member->importance);
            if (isEnemy)
            {
                const ESP::EnemyParts parts = GetParts(*member, *member->enemy.section);
                showName |= parts.name;
                showDistance |= parts.distance;
            }
        }
        std::sort(types.begin(), types.end(), [](const Type& lhs, const Type& rhs) {
            return lhs.importance != rhs.importance ? lhs.importance > rhs.importance : lhs.count != rhs.count ? lhs.count > rhs.count : *lhs.name < *rhs.name;
        });

        std::vector<std::string> lines(1);
        if (!showName)
            lines.back() = std::to_string(members.size()) + "x";
        else
        {
            constexpr size_t MAX_LINE = 36;
            for (const Type& type : types)
            {
                std::string part = *type.name;
                if (type.count > 1)
                    part = isEnemy ? std::to_string(type.count) + "x " + part : part + " x" + std::to_string(type.count);
                if (!lines.back().empty())
                {
                    lines.back() += ",";
                    if (lines.back().size() + part.size() > MAX_LINE)
                        lines.emplace_back();
                    else
                        lines.back() += " ";
                }
                lines.back() += part;
            }
        }
        if (showDistance)
        {
            const bool isShort = isEnemy ? declutter.shortEnemyLabels : declutter.shortItemLabels;
            lines.back() += isShort ? " " + DistanceText(distance) : " [" + DistanceText(distance) + "]";
        }
        return lines;
    }

    // Decides whether the group is shown as one
    void UpdateGroup(Grouping::Group& group, const ESP::GroupSettings& settings, float distance, bool aimedAt)
    {
        // It's shown separately again a bit closer than where it was put together
        const float startDistance = settings.startDistance * (group.collapsed ? 0.9f : 1.0f);
        group.collapsed = (int)group.members.size() >= settings.minSize && distance > startDistance;

        // Looking around shouldn't expand everything on the way, and what is expanded can be left for a moment
        constexpr float EXPAND_TIME = 0.15f;
        const float deltaTime = ImGui::GetIO().DeltaTime;
        group.aimTime = std::clamp(group.aimTime + (aimedAt ? deltaTime : -deltaTime / 2.0f), 0.0f, EXPAND_TIME);
        if (!group.collapsed || !settings.expandAimedAt || group.aimTime <= 0.0f)
            group.expanded = false;
        else if (group.aimTime >= EXPAND_TIME)
            group.expanded = true;
    }

    // Adds the label of a group to the list. Its text is above its enemies or below its items.
    void AddGroup(Entries& labels, const Grouping::Group& group, const std::vector<Entry*>& members, float distance)
    {
        Entry label;
        label.id = &group;
        label.isGroup = true;
        label.kind = members.front()->kind;
        label.distance = distance;
        label.outside = members.front()->outside; // the others are too
        label.position = app::Vector3(group.center.x, group.center.y, group.center.z);
        if (!Math::WorldToScreen(label.position, label.screenPos))
            return; // they are next to the camera, so there is nothing to see

        const bool isEnemy = label.kind == Entry::Kind::Enemy;
        const Entry* leader = nullptr; // whose colors are used
        std::vector<const Entry*> all;
        for (const Entry* member : members)
        {
            const bool isVisible = isEnemy && member->enemy.info->visible;
            const bool isLeaderVisible = leader && isEnemy && leader->enemy.info->visible;
            if (!leader || (isVisible != isLeaderVisible ? isVisible : member->importance > leader->importance))
                leader = member;
            all.push_back(member);
            label.importance = all.size() == 1 ? member->importance : (std::max)(label.importance, member->importance);
            label.awake |= member->awake;
            label.aimedAt |= member->aimedAt;
            if (member->inFront)
                label.screenPos.y = isEnemy ? (std::min)(label.screenPos.y, member->enemy.boxMin.y) : (std::max)(label.screenPos.y, member->screenPos.y);
        }
        const ESP::Declutter& settings = declutter;
        if (!isEnemy && settings.itemDots && distance > settings.itemDotDistance)
            return; // all of them are only dots

        label.color = leader->color;
        label.outlineColor = leader->outlineColor;
        label.enemy.boxMin = label.enemy.boxMax = label.screenPos;
        for (std::string& line : GetGroupText(all, distance))
            (isEnemy ? label.upperLines : label.lowerLines).push_back({ std::move(line), label.color });
        for (Entry* member : members)
            member->grouped = true;
        labels.push_back(std::move(label));
    }

    void GroupEntries(Entries& entries, Entry::Kind kind, const ESP::GroupSettings& settings, Grouping& grouping)
    {
        if (!settings.enabled)
            return;

        static std::vector<Grouping::Thing> things;
        static std::vector<Entry*> owners;
        things.clear();
        owners.clear();
        for (Entry& entry : entries)
        {
            if (entry.kind != kind || !CanBeGrouped(entry, settings))
                continue;
            const size_t type = (settings.sameType ? std::hash<std::string>()(GetGroupName(entry)) : 0) * 2 + (entry.outside ? 1 : 0);
            things.push_back({ entry.id, type, { entry.position.x, entry.position.y, entry.position.z } });
            owners.push_back(&entry);
        }

        static Entries labels;
        static std::vector<Entry*> members;
        labels.clear();
        for (Grouping::Group* group : grouping.Update(things, settings.radius))
        {
            members.clear();
            float distance = (std::numeric_limits<float>::max)();
            bool aimedAt = false;
            for (size_t member : group->members)
            {
                members.push_back(owners[member]);
                distance = (std::min)(distance, owners[member]->distance);
                aimedAt |= owners[member]->aimedAt;
            }
            UpdateGroup(*group, settings, distance, aimedAt);
            if (group->expanded)
                for (Entry* member : members)
                    member->ungrouped = true;
            else if (group->collapsed)
                AddGroup(labels, *group, members, distance);
        }

        std::erase_if(entries, [&](const Entry& entry) { return entry.kind == kind && !entry.inFront; });
        std::move(labels.begin(), labels.end(), std::back_inserter(entries));
    }

    void GroupEntries(Entries& entries)
    {
        static Grouping enemies, items;
        GroupEntries(entries, Entry::Kind::Enemy, declutter.enemyGroups, enemies);
        GroupEntries(entries, Entry::Kind::Item, declutter.itemGroups, items);
    }

    // ---- Details

    constexpr ESP::EnemyParts NOTHING = { false, false, false, false, false, false, false, false };

    // 0 up to the start, 1 from the end on
    float GetFarness(float distance, int start, int end)
    {
        return std::clamp((distance - start) / (std::max)(end - start, 1), 0.0f, 1.0f);
    }

    // The highest one gets the space for its label first, and the closer one if it's the same
    int GetRank(const Entry& entry)
    {
        int rank = (int)entry.importance * 10 + (entry.awake ? 5 : 0);
        if (entry.locked)
            rank += 400;
        if (entry.aimedAt)
            rank += 200;
        else if (entry.ungrouped)
            rank += 100;
        if (entry.outside && !IsRevealed(entry))
            rank -= 1000; // everything inside comes first
        return rank;
    }

    float GetOpacity(const Entry& entry)
    {
        const ESP::Declutter& settings = declutter;
        if (IsRevealed(entry) || entry.locked)
            return 1.0f;
        float opacity = 1.0f;
        if (settings.fade && entry.importance != ESP::Importance::High)
            opacity = 1.0f + (settings.minOpacity - 1.0f) * GetFarness(entry.distance, settings.fadeStart, settings.fadeEnd);
        const ESP::ZoneFilter& filter = GetZoneFilter(entry);
        if (entry.outside && filter.outside == ESP::ZoneFilter::Outside::Dim)
            opacity = (std::min)(opacity, filter.opacity);
        return opacity;
    }

    // Aiming at something or going through a door shouldn't make anything flash
    void SmoothOpacity(Entries& entries)
    {
        struct State
        {
            float opacity;
            unsigned lastFrame;
        };
        static std::unordered_map<const void*, State> states;
        static unsigned frame = 0;

        const auto dims = [](const ESP::ZoneFilter& filter) { return filter.enabled && filter.outside == ESP::ZoneFilter::Outside::Dim; };
        const ESP::Declutter& settings = declutter;
        if (!settings.fade && !dims(settings.enemyZones) && !dims(settings.itemZones))
        {
            states.clear();
            return;
        }

        frame++;
        const float part = 1.0f - std::exp(-ImGui::GetIO().DeltaTime / 0.04f);
        for (Entry& entry : entries)
        {
            const auto [state, isNew] = states.try_emplace(entry.id, State{ entry.opacity, frame });
            float& shown = state->second.opacity;
            if (std::abs(entry.opacity - shown) < 0.01f)
                shown = entry.opacity;
            else
                shown += (entry.opacity - shown) * part;
            state->second.lastFrame = frame;
            entry.opacity = shown;
        }
        std::erase_if(states, [](const auto& state) { return state.second.lastFrame != frame; });
    }

    void ApplyDetail(Entries& entries)
    {
        const ESP::Declutter& settings = declutter;
        for (Entry& entry : entries)
        {
            const bool revealed = IsRevealed(entry);
            entry.opacity = GetOpacity(entry);
            entry.rank = GetRank(entry);
            // Whole sizes, because every size needs its own characters in the font texture
            const float farness = revealed ? 0.0f : GetFarness(entry.distance, settings.scaleTextStart, settings.scaleTextEnd);
            if (settings.scaleText)
                entry.textSize = std::round(settings.maxTextSize + (settings.minTextSize - settings.maxTextSize) * farness);

            if (entry.isGroup)
                continue; // it already has its text
            if (IsOnlyDot(entry))
            {
                entry.enemy.parts = NOTHING;
                entry.dot = true;
                continue;
            }
            const bool hasLabel = !entry.grouped || revealed || entry.locked;
            if (entry.kind == Entry::Kind::Enemy)
            {
                entry.enemy.parts = revealed ? settings.focusParts : GetParts(entry, *entry.enemy.section);
                entry.dot = entry.enemy.parts.dot || (!hasLabel && settings.hiddenDots && !ShowsBody(entry));
                if (entry.enemy.section->showInfo && hasLabel)
                    AddEnemyLines(entry);
            }
            else
            {
                entry.dot = settings.itemDots && !revealed && entry.distance > settings.itemDotDistance && entry.importance != ESP::Importance::High;
                if (!hasLabel)
                    entry.dot |= settings.hiddenDots;
                else if (!entry.dot)
                    AddItemLines(entry);
            }
        }
    }

    // ---- Texts

    enum class Align
    {
        Below, // the position is at the top of the text
        Above, // the position is at the bottom of the text
    };

    // Centered horizontally. Returns the height.
    float DrawLabel(const ImVec2& pos, ImU32 color, ImU32 outlineColor, const std::string& text, Align align = Align::Below)
    {
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        const ImVec2 size = ImGui::CalcTextSize(text.c_str());
        const ImVec2 topLeft(pos.x - size.x / 2, align == Align::Above ? pos.y - size.y : pos.y);
        for (const ImVec2& offset : { ImVec2(1, 1), ImVec2(-1, -1), ImVec2(1, -1), ImVec2(-1, 1) })
            drawList->AddText(ImVec2(topLeft.x + offset.x, topLeft.y + offset.y), outlineColor, text.c_str());
        drawList->AddText(topLeft, color, text.c_str());
        return size.y;
    }

    // While it exists, texts have the size of this entry
    struct TextSizeScope
    {
        const bool changed;

        explicit TextSizeScope(const Entry& entry) : changed(entry.textSize > 0.0f)
        {
            if (changed)
                ImGui::PushFont(nullptr, entry.textSize);
        }
        ~TextSizeScope()
        {
            if (changed)
                ImGui::PopFont();
        }
        TextSizeScope(const TextSizeScope&) = delete;
        TextSizeScope& operator=(const TextSizeScope&) = delete;
    };

    // Where the texts are if nothing is in the way: the upper ones end at the first point, the lower ones start at the second
    void GetLabelAnchors(const Entry& entry, ImVec2& upper, ImVec2& lower)
    {
        const float gap = entry.dot || entry.isGroup ? DOT_RADIUS + 1.0f : 0.0f;
        if (entry.kind == Entry::Kind::Enemy)
        {
            const float center = (entry.enemy.boxMin.x + entry.enemy.boxMax.x) / 2.0f;
            upper = ImVec2(center, entry.enemy.boxMin.y - gap);
            lower = ImVec2(center, entry.enemy.boxMax.y + (entry.enemy.hasBox ? 0.0f : gap));
        }
        else
        {
            upper = ImVec2(entry.screenPos.x, entry.screenPos.y - gap);
            lower = ImVec2(entry.screenPos.x, entry.screenPos.y + gap);
        }
    }

    void ArrangeLabels(Entries& entries)
    {
        const ESP::Declutter& settings = declutter;
        if (!settings.avoidOverlap && !settings.limitLabels)
            return;

        static LabelLayout layout;
        static std::vector<LabelLayout::Label> labels;
        static std::vector<Entry*> owners;
        labels.clear();
        owners.clear();
        for (Entry& entry : entries)
        {
            if (entry.upperLines.empty() && entry.lowerLines.empty())
                continue;
            TextSizeScope textSize(entry);
            for (const std::vector<Line>* lines : { &entry.upperLines, &entry.lowerLines })
                for (const Line& line : *lines)
                {
                    const ImVec2 size = ImGui::CalcTextSize(line.text.c_str());
                    entry.labelSize = ImVec2((std::max)(entry.labelSize.x, size.x), entry.labelSize.y + size.y);
                }

            ImVec2 upper, lower;
            GetLabelAnchors(entry, upper, lower);
            entry.labelPos = entry.kind == Entry::Kind::Enemy
                ? ImVec2(upper.x - entry.labelSize.x / 2.0f, upper.y - entry.labelSize.y)
                : ImVec2(lower.x - entry.labelSize.x / 2.0f, lower.y);

            LabelLayout::Label& label = labels.emplace_back();
            label.id = entry.id;
            label.pos = entry.labelPos;
            label.size = entry.labelSize;
            label.priority = entry.rank;
            label.distance = entry.distance;
            owners.push_back(&entry);
        }

        LabelLayout::Options options;
        options.overlap = !settings.avoidOverlap ? LabelLayout::Overlap::Allow
            : settings.moveLabels ? LabelLayout::Overlap::Move : LabelLayout::Overlap::Hide;
        options.maxMove = settings.maxLabelMove / 100.0f * G::screenHeight;
        options.maxLabels = settings.limitLabels ? settings.maxLabels : 0;
        options.screen = ImVec2((float)G::screenWidth, (float)G::screenHeight);
        options.deltaTime = ImGui::GetIO().DeltaTime;
        layout.Arrange(labels, options);

        for (size_t i = 0; i < labels.size(); i++)
        {
            Entry& entry = *owners[i];
            entry.arranged = settings.avoidOverlap;
            entry.labelVisible = labels[i].visible;
            entry.labelOffset = labels[i].offset;

            if (!entry.labelVisible && settings.hiddenDots && !entry.isGroup && !ShowsBody(entry))
                entry.dot = true;
        }
    }

    // ---- Drawing

    void DrawTexts(const Entry& entry)
    {
        if (!entry.labelVisible)
            return;
        TextSizeScope textSize(entry);
        const ImU32 outlineColor = FadeOutline(entry.outlineColor, entry.opacity);

        if (entry.arranged)
        {
            ImVec2 pos(entry.labelPos.x + entry.labelSize.x / 2.0f, entry.labelPos.y + entry.labelOffset);
            for (const std::vector<Line>* lines : { &entry.upperLines, &entry.lowerLines })
                for (const Line& line : *lines)
                    pos.y += DrawLabel(pos, Fade(line.color, entry.opacity), outlineColor, line.text);
            return;
        }

        ImVec2 upper, lower;
        GetLabelAnchors(entry, upper, lower);
        for (auto line = entry.upperLines.rbegin(); line != entry.upperLines.rend(); ++line)
            upper.y -= DrawLabel(upper, Fade(line->color, entry.opacity), outlineColor, line->text, Align::Above);
        for (const Line& line : entry.lowerLines)
            lower.y += DrawLabel(lower, Fade(line.color, entry.opacity), outlineColor, line.text);
    }

    // From a label that was moved away to what it belongs to
    void DrawLabelLine(const Entry& entry)
    {
        if (!declutter.labelLines || !entry.arranged || !entry.labelVisible || entry.labelSize.y <= 0.0f)
            return;
        ImVec2 target, lower;
        GetLabelAnchors(entry, target, lower);
        if (entry.kind == Entry::Kind::Item)
            target = entry.screenPos;
        const float top = entry.labelPos.y + entry.labelOffset;
        const float bottom = top + entry.labelSize.y;
        const float start = bottom < target.y ? bottom : top;
        if (std::abs(entry.labelOffset) < entry.labelSize.y * 0.5f || (top <= target.y && target.y <= bottom))
            return;
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddLine(ImVec2(target.x, start), target, Fade(entry.outlineColor, entry.opacity * entry.opacity * 0.5f), 3.0f);
        drawList->AddLine(ImVec2(target.x, start), target, Fade(entry.color, entry.opacity * 0.8f));
    }

    void DrawDot(const Entry& entry)
    {
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        if (entry.opacity < 1.0f) // the outline can't be under it
            drawList->AddCircle(entry.screenPos, DOT_RADIUS + 0.5f, FadeOutline(entry.outlineColor, entry.opacity), 12);
        else
            drawList->AddCircleFilled(entry.screenPos, DOT_RADIUS + 1.0f, entry.outlineColor, 12);
        drawList->AddCircleFilled(entry.screenPos, DOT_RADIUS, Fade(entry.color, entry.opacity), 12);
    }

    void DrawBox(const Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const ImVec2& boxMin = enemy.boxMin;
        const ImVec2& boxMax = enemy.boxMax;
        const ImU32 color = Fade(enemy.highlighted ? Aimbot::settings.targetHighlightColor : enemy.section->boxesColor, entry.opacity);
        const ImU32 outlineColor = FadeOutline(enemy.section->boxesOutlineColor, entry.opacity);
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRect(ImVec2(boxMin.x - 1.0f, boxMin.y - 1.0f), ImVec2(boxMax.x + 1.0f, boxMax.y + 1.0f), outlineColor);
        drawList->AddRect(ImVec2(boxMin.x + 1.0f, boxMin.y + 1.0f), ImVec2(boxMax.x - 1.0f, boxMax.y - 1.0f), outlineColor);
        drawList->AddRect(boxMin, boxMax, color);
    }

    void DrawHealthBar(const Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const ESP::AgentESPSection& section = *enemy.section;
        const float ratio = enemy.health / enemy.healthMax;
        const float height = enemy.boxMax.y - enemy.boxMin.y;
        const ImVec2 topRight(enemy.boxMin.x - 2, enemy.boxMin.y);
        const ImVec2 bottomLeft(enemy.boxMin.x - (section.healthBarThickness + 4.0f), enemy.boxMin.y + height);
        const ImVec2 fillBottomLeft(bottomLeft.x + 1, bottomLeft.y);
        const ImVec2 fillTopRight(topRight.x - 1, fillBottomLeft.y - (height - 2) * ratio - 2.0f);
        // Green when full, yellow at half, red when almost dead
        const ImVec4 color((std::min)((2.0f * (100 - (ratio * 100.0f))) / 100.0f, 1.0f), (std::min)((2.0f * (ratio * 100.0f)) / 100.0f, 1.0f), 0.0f, 1.0f);

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRect(bottomLeft, topRight, FadeOutline(IM_COL32_BLACK, entry.opacity));
        drawList->AddRectFilled(fillBottomLeft, fillTopRight, Fade(color, entry.opacity));

        if (section.healthBarText && (ratio != 1.0f || section.healthBarTextFull))
        {
            TextSizeScope textSize(entry);
            DrawLabel(ImVec2(fillTopRight.x - (section.healthBarThickness / 2), fillTopRight.y), Fade(section.healthBarTextColor, entry.opacity),
                FadeOutline(section.healthBarTextOutlineColor, entry.opacity), std::to_string(llround(enemy.health)), Align::Above);
        }
    }

    // Without parts, it depends on the visibility of each limb
    void DrawSkeleton(const Entry& entry, const ESP::EnemyParts* parts)
    {
        Enemy::EnemyInfo& info = *entry.enemy.info;
        for (const auto& bones : Enemy::skeletonBones)
        {
            // Missing bones are skipped, but without the first one the whole limb is
            app::HumanBodyBones__Enum fromBone = bones.front();
            const Enemy::Bone* from = info.getBone(fromBone);
            for (size_t i = 1; from && i < bones.size(); i++)
            {
                const Enemy::Bone* to = info.getBone(bones[i]);
                if (!to)
                    continue;

                const bool isVisible = from->visible || to->visible;
                const ESP::AgentESPSection& section = isVisible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;
                ImVec2 fromPos, toPos;
                const bool isShown = parts ? parts->skeleton : GetParts(entry, section).skeleton;
                if (isShown
                    && GetBoneScreenPosition(info, (int)fromBone, fromPos) && GetBoneScreenPosition(info, (int)bones[i], toPos))
                    ImGui::GetBackgroundDrawList()->AddLine(fromPos, toPos, Fade(section.skeletonColor, entry.opacity), section.skeletonThickness);

                fromBone = bones[i];
                from = to;
            }
        }
    }

    void DrawEntry(const Entry& entry)
    {
        const bool isEnemy = entry.kind == Entry::Kind::Enemy && !entry.isGroup;
        const EnemyDetails& enemy = entry.enemy;
        if (isEnemy && enemy.parts.box && enemy.hasBox)
            DrawBox(entry);
        if (isEnemy && enemy.parts.healthBar && enemy.hasBox)
            DrawHealthBar(entry);
        if (!entry.arranged)
            DrawTexts(entry);
        if (isEnemy)
            DrawSkeleton(entry, IsRevealed(entry) || IsOnlyDot(entry) ? &enemy.parts : nullptr);
        if (entry.dot)
            DrawDot(entry);
    }

    void Draw(const Entries& entries)
    {
        for (const Entry& entry : entries)
            DrawLabelLine(entry);
        for (const Entry& entry : entries)
            DrawEntry(entry);
        // Nothing covers arranged labels
        for (const Entry& entry : entries)
            if (entry.arranged)
                DrawTexts(entry);
    }

    // ---- Aimbot

    void RenderAimbotESP()
    {
        if (Aimbot::settings.renderFOV && G::cameraFov > 1.0f && G::cameraAspect > 0.1f)
        {
            float vertFOV = G::cameraFov;
            float vFOVRad = (float)ANG_RAD(vertFOV);
            float camHeight = tanf(vFOVRad * 0.5f);
            float camAspect = G::cameraAspect;
            float hFOVRad = atanf(camHeight * camAspect) * 2.0f;

            float radAimbotFOV = (float)ANG_RAD(Aimbot::settings.aimFov);
            float circleRadius = (tanf(radAimbotFOV / 2.0f) / tanf(hFOVRad / 2.0f)) * (G::screenWidth / 2.0f);
            ImGui::GetBackgroundDrawList()->AddCircle({ G::screenWidth / 2.0f, G::screenHeight / 2.0f }, circleRadius, ImGui::GetColorU32(Aimbot::settings.aimFovColor));
        }

        if (Aimbot::settings.hitPointMarker)
        {
            app::Vector3 hitWorldPos{};
            app::eLimbDamageType__Enum hitLimbType = app::eLimbDamageType__Enum::Normal;
            if (Aimbot::GetExpectedHitPoint(hitWorldPos, hitLimbType))
            {
                ImVec2 hitScreenPos;
                if (Math::WorldToScreen(hitWorldPos, hitScreenPos))
                {
                    ImVec4 colorVec = Aimbot::settings.hitPointNormalColor;
                    if (hitLimbType == app::eLimbDamageType__Enum::Weakspot)
                        colorVec = Aimbot::settings.hitPointWeakspotColor;
                    else if (hitLimbType == app::eLimbDamageType__Enum::Armor)
                        colorVec = Aimbot::settings.hitPointArmorColor;

                    const float half = Aimbot::settings.hitPointSize;
                    const float thickness = Aimbot::settings.hitPointThickness;
                    const ImU32 color = ImGui::GetColorU32(colorVec);
                    const ImU32 outlineColor = IM_COL32(0, 0, 0, static_cast<int>(colorVec.w * 220.0f));

                    ImDrawList* drawList = ImGui::GetBackgroundDrawList();
                    const ImVec2 p1(hitScreenPos.x - half, hitScreenPos.y - half);
                    const ImVec2 p2(hitScreenPos.x + half, hitScreenPos.y + half);
                    const ImVec2 p3(hitScreenPos.x - half, hitScreenPos.y + half);
                    const ImVec2 p4(hitScreenPos.x + half, hitScreenPos.y - half);

                    drawList->AddLine(p1, p2, outlineColor, thickness + 2.0f);
                    drawList->AddLine(p3, p4, outlineColor, thickness + 2.0f);
                    drawList->AddLine(p1, p2, color, thickness);
                    drawList->AddLine(p3, p4, color, thickness);
                }
            }
        }
    }
}

void RenderESP()
{
    std::shared_lock<std::shared_mutex> levelLock(G::levelMtx);

    // All Unity main-thread-only queries (GameState, Camera, Screen, FOV) are cached in
    // hkLocalPlayerAgent_Update so RenderESP stays crash-safe on D3D12 / FrameGen pacing threads.
    if (!G::inLevel || !G::localPlayer || !G::mainCamera)
        return;

    if (G::screenWidth <= 0 || G::screenHeight <= 0)
        return;

    {
        std::lock_guard<std::mutex> lock(G::matrixMtx);
        G::renderViewMatrix = G::viewMatrix;
    }

    UpdateSettings();
    static Entries entries;
    entries.clear();
    const std::shared_ptr<Enemy::EnemyVec> enemies = Enemy::enemiesReady.load(); // the entries point into it
    if (enemies && ESP::enemyESP.toggleKey.isToggled())
        CollectEnemies(entries, *enemies);
    if (ESP::worldESPToggleKey.isToggled())
        CollectItems(entries);
    ImGui::PushFont(G::espFont);
    FindFocus(entries);
    GroupEntries(entries);
    ApplyDetail(entries);
    SmoothOpacity(entries);
    ArrangeLabels(entries);
    Draw(entries);
    ImGui::PopFont();

    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays
    }
}

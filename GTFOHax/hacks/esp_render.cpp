#include "esp_render.h"
#include "globals.h"
#include "hacks/aimbot.h"
#include "hacks/enemy.h"
#include "hacks/esp.h"
#include "hacks/label_layout.h"
#include "i18n/i18n.h"
#include "utils/math.h"
#include <helpers.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <numbers>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// Everything the ESP shows goes through one list. Collect* add what is in range, in the order it is drawn in, without
// what is hidden because it's out of reach. FindFocus, ApplyDetail, CombineLabels and ArrangeLabels decide how much of it
// is shown and where, and Draw draws it.
// What is behind the camera is in there too if labels are combined or moved. They would change whenever the player turns
// if that depended on what is on the screen.
namespace
{
    // What is shown of an enemy
    struct EnemyParts
    {
        bool box = false;
        bool healthBar = false;
        bool skeleton = false;
        bool name = false;
        bool type = false;
        bool health = false;
        bool distance = false;
    };

    struct EnemyDetails
    {
        const Enemy::EnemyInfo* info = nullptr;
        const Enemy::RenderFrame::Pose* pose = nullptr;
        const ESP::AgentESPSection* section = nullptr;
        EnemyParts parts;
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

    // Texts that are shown together, if labels are combined or moved
    struct EntryLabel
    {
        ImVec2 anchor; // the middle of the edge that is next to what it belongs to
        ImVec2 pos;
        ImVec2 size;
        bool visible = false;
        float offset = 0.0f; // how far it was moved down

        // The same in LabelLayout's coordinates
        ImVec2 layoutAnchor;
        LabelLayout::Label layout;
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
        std::string shortName; // for labels that stand for several things
        std::string note; // shown below the name
        float distance = 0.0f;
        app::Vector3 position;
        ImVec2 screenPos;
        bool behind = false; // the camera. Nothing on the screen is valid then.
        ImU32 color = 0;
        ImU32 outlineColor = 0;
        ESP::Importance importance = ESP::Importance::Normal;
        bool awake = false;
        int rank = 0;         // which label gets the space
        bool aimedAt = false; // for a moment already, so looking around doesn't change anything
        bool locked = false;  // the aimbot's target
        bool dimmed = false;  // because it's out of reach
        EnemyDetails enemy;   // only for enemies

        bool combined = false; // it has no label, because the one of another entry stands for it too

        bool dot = false;
        float opacity = 1.0f;

        // The texts, from top to bottom. The upper ones end at the top of an enemy's box, the lower ones start at its
        // bottom. Items only have lower ones.
        std::vector<Line> upperLines;
        std::vector<Line> lowerLines;
        bool arranged = false; // whether they are where the labels are
        EntryLabel upperLabel;
        EntryLabel lowerLabel;
    };

    using Entries = std::vector<Entry>;

    // What makes the screen less crowded. These values work well in all levels, so they aren't settings.
    constexpr float FOCUS_RADIUS = 0.08f; // what counts as aimed at, as a part of the screen height
    constexpr float DIMMED_OPACITY = 0.65f;
    constexpr float MAX_LABEL_MOVE = 0.25f; // as a part of the screen height
    // How far apart things can be for one label, as a part of the distance to the closer one, but at least in meters
    constexpr float COMBINE_DISTANCE = 0.25f, MIN_COMBINE_DISTANCE = 5.0f;

    // ---- The camera

    struct Camera
    {
        app::Vector3 position;
        float focalLength = 1.0f; // in pixels
        float fullTurn = 0.0f;    // 360 degrees in LabelLayout's coordinates
    };
    Camera camera;

    // Something right next to the camera would be far outside of the screen, and stretch the box and the skeleton
    constexpr float MIN_DEPTH = 0.3f;

    // Labels that depend on each other
    bool AreLabelsArranged()
    {
        return ESP::declutter.overlap != ESP::Overlap::Normal;
    }

    // Returns false if it isn't needed because it's behind the camera
    bool GetScreenPosition(const app::Vector3& position, ImVec2& screenPos, bool& behind)
    {
        behind = !Math::WorldToScreen(position, screenPos, AreLabelsArranged() ? MIN_DEPTH : 0.0f);
        return !behind || AreLabelsArranged();
    }

    // ---- Items

    bool IsInRange(const ESP::WorldESPItem& settings, float distance)
    {
        return settings.enabled && (ESP::revealAll || distance <= settings.renderDistance);
    }

    // Shown differently because of that
    bool IsOutOfReach(const Rooms::Location& location, bool isExempt)
    {
        return ESP::declutter.outOfReach != ESP::OutOfReach::Normal && !ESP::revealAll && !isExempt && location.known && !location.reachable;
    }

    bool IsOutOfReachHidden()
    {
        return ESP::declutter.outOfReach == ESP::OutOfReach::Hidden;
    }

    struct Place
    {
        app::Vector3 position;
        ImVec2 screenPos;
        bool behind = false;
        bool dimmed = false;
    };

    // Returns false if nothing can be shown there. Objects without a position are at the origin.
    bool GetPlace(const app::Vector3& position, Place& place)
    {
        if (position.x == 0.0f && position.y == 0.0f && position.z == 0.0f)
            return false;
        place.position = position;
        return GetScreenPosition(position, place.screenPos, place.behind);
    }

    // Whether it's shown with these settings
    bool IsShown(const ESP::WorldESPItem& settings, float distance, const Rooms::Location& location, Place& place)
    {
        place.dimmed = IsOutOfReach(location, settings.importance == ESP::Importance::High);
        return IsInRange(settings, distance) && !(place.dimmed && IsOutOfReachHidden());
    }

    Entry& AddItem(Entries& entries, const void* id, const ESP::WorldESPItem& settings, const Place& place, float distance, std::string name)
    {
        Entry& entry = entries.emplace_back();
        entry.id = id;
        entry.name = std::move(name);
        entry.distance = distance;
        entry.position = place.position;
        entry.screenPos = place.screenPos;
        entry.behind = place.behind;
        entry.color = ImGui::GetColorU32(settings.renderColor);
        entry.outlineColor = ImGui::GetColorU32(settings.outlineColor);
        entry.dimmed = place.dimmed;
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

    bool GetBoneScreenPosition(const Enemy::RenderFrame::Pose& pose, int bone, ImVec2& screenPos)
    {
        return Math::WorldToScreen(pose.bones[bone], screenPos, MIN_DEPTH);
    }

    // Around all bones that are in front of the camera
    bool GetBox(const Enemy::EnemyInfo& info, const Enemy::RenderFrame::Pose& pose, ImVec2& boxMin, ImVec2& boxMax)
    {
        constexpr float FAR_AWAY = (std::numeric_limits<float>::max)();
        boxMin = ImVec2(FAR_AWAY, FAR_AWAY);
        boxMax = ImVec2(-FAR_AWAY, -FAR_AWAY);
        bool hasBox = false;
        for (int i = 0; i < 64; i++)
        {
            ImVec2 pos;
            if (!info.hasBone[i] || !GetBoneScreenPosition(pose, i, pos))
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

    bool IsAwake(const app::EnemyAgent__Fields& agent)
    {
        return agent.AI && (agent.AI->fields._.m_mode == app::AgentMode__Enum::Agressive || agent.AI->fields._.m_mode == app::AgentMode__Enum::Patrolling);
    }

    void AddEnemy(Entries& entries, const Enemy::EnemyInfo& info, const Enemy::RenderFrame::Pose& pose)
    {
        const ESP::AgentESPSection& section = info.visible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;
        if (!info.enemyAgent->fields.m_alive || !section.show || (info.distance > section.renderDistance && !ESP::revealAll))
            return;

        constexpr auto HEAD = app::HumanBodyBones__Enum::Head;
        if (!info.useFallback && !info.getBone(HEAD))
            return;
        const app::Vector3& position = info.useFallback ? pose.fallback : pose.bones[(int)HEAD];
        ImVec2 headPos;
        bool behind;
        if (!GetScreenPosition(position, headPos, behind))
            return;

        const app::eEnemyType__Enum type = info.enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField;
        const bool locked = Aimbot::settings.toggleKey.isToggled() && Aimbot::IsLockedTarget(info.enemyAgent);
        const bool awake = IsAwake(info.enemyAgent->fields);
        const bool isImportant = type == app::eEnemyType__Enum::Boss || info.isScout;
        const bool outOfReach = IsOutOfReach(info.location, locked);
        if (outOfReach && IsOutOfReachHidden())
            return;

        Entry& entry = entries.emplace_back();
        entry.kind = Entry::Kind::Enemy;
        entry.id = info.enemyAgent;
        entry.name = GetEnemyName(info);
        entry.shortName = GetShortEnemyName(entry.name);
        entry.distance = info.distance;
        entry.position = position;
        entry.screenPos = headPos;
        entry.behind = behind;
        entry.color = ImGui::GetColorU32(section.textColor);
        entry.outlineColor = ImGui::GetColorU32(section.textOutlineColor);

        EnemyDetails& enemy = entry.enemy;
        enemy.info = &info;
        enemy.pose = &pose;
        enemy.section = &section;
        enemy.type = type;
        const auto* damage = reinterpret_cast<app::Dam_SyncedDamageBase*>(info.enemyAgent->fields.Damage);
        enemy.health = damage->fields._Health_k__BackingField;
        enemy.healthMax = damage->fields._HealthMax_k__BackingField;
        enemy.boxMin = enemy.boxMax = headPos;
        enemy.hasBox = !info.useFallback && GetBox(info, pose, enemy.boxMin, enemy.boxMax);
        entry.importance = isImportant ? ESP::Importance::High : ESP::Importance::Normal;
        entry.awake = awake;
        entry.locked = locked;
        entry.dimmed = outOfReach;
        enemy.highlighted = entry.locked && Aimbot::settings.targetHighlight;
    }

    void CollectEnemies(Entries& entries, const Enemy::RenderFrame& frame)
    {
        if (!frame.enemies)
            return;
        // The closest one is drawn last, on top of the others
        static std::vector<std::pair<const Enemy::EnemyInfo*, const Enemy::RenderFrame::Pose*>> sorted;
        sorted.clear();
        for (size_t i = 0; i < frame.enemies->size(); i++)
            sorted.push_back({ (*frame.enemies)[i].get(), &frame.poses[i] });
        std::sort(sorted.begin(), sorted.end(), [](const auto& lhs, const auto& rhs) { return lhs.first->distance > rhs.first->distance; });

        for (const auto& [enemy, pose] : sorted)
            AddEnemy(entries, *enemy, *pose);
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

    ImVec2 GetViewCenter()
    {
        return ImVec2(G::viewPos.x + G::viewSize.x / 2.0f, G::viewPos.y + G::viewSize.y / 2.0f);
    }

    // In borderless fullscreen, the game scales its picture up to the size of the monitor, with black bars if it has
    // another shape. We draw on top of the result.
    void FindView()
    {
        const ImVec2& window = ImGui::GetIO().DisplaySize;
        const ImVec2 game((float)G::screenWidth, (float)G::screenHeight);
        const float scale = (std::min)(window.x / game.x, window.y / game.y);
        G::viewSize = ImVec2(game.x * scale, game.y * scale);
        // Resolutions are rounded, that isn't another shape
        if (std::abs(G::viewSize.x - window.x) < 4.0f && std::abs(G::viewSize.y - window.y) < 4.0f)
            G::viewSize = window;
        G::viewPos = ImVec2((window.x - G::viewSize.x) / 2.0f, (window.y - G::viewSize.y) / 2.0f);

        // The camera is where the planes through the middle of the screen and the one without any depth meet
        const app::Matrix4x4& m = G::renderViewMatrix;
        const app::Vector3 right(m.m00, m.m01, m.m02), up(m.m10, m.m11, m.m12), forward(m.m30, m.m31, m.m32);
        auto cross = [](const app::Vector3& a, const app::Vector3& b) {
            return app::Vector3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x);
        };
        const app::Vector3 a = cross(up, forward), b = cross(forward, right), c = cross(right, up);
        const float determinant = Math::DotProduct(right, a);
        if (determinant == 0.0f)
            return;
        auto solve = [&](float a, float b, float c) { return -(m.m03 * a + m.m13 * b + m.m33 * c) / determinant; };
        camera.position = app::Vector3(solve(a.x, b.x, c.x), solve(a.y, b.y, c.y), solve(a.z, b.z, c.z));
        camera.focalLength = std::sqrt(Math::DotProduct(up, up) / Math::DotProduct(forward, forward)) * G::viewSize.y / 2.0f;
        camera.fullTurn = 2.0f * std::numbers::pi_v<float> * camera.focalLength;
    }

    // Finds what is closest to the crosshair. What it passes on the way to something else doesn't count, and what was
    // aimed at stays for a moment.
    void FindFocus(Entries& entries)
    {
        constexpr float AIM_TIME = 0.12f, KEEP_TIME = 0.3f;
        static const void* previous = nullptr;
        static const void* current = nullptr;
        static float aimTime = 0.0f, lostTime = 0.0f;

        const ImVec2 center = GetViewCenter();
        const float radius = FOCUS_RADIUS * G::viewSize.y;
        float bestDistance = radius;
        Entry* best = nullptr;
        for (Entry& entry : entries)
        {
            if (entry.behind)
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
            // What is out of reach only counts if nothing else is there
            const bool isPreferred = best && entry.dimmed != best->dimmed;
            if (distance >= radius || (isPreferred && entry.dimmed))
                continue;
            if (isPreferred || distance < bestDistance || (best && distance == bestDistance && entry.distance < best->distance))
            {
                bestDistance = distance;
                best = &entry;
            }
        }
        const void* found = best ? best->id : nullptr;
        const float deltaTime = ImGui::GetIO().DeltaTime;
        aimTime = found && found == previous ? aimTime + deltaTime : 0.0f;
        lostTime = found ? 0.0f : lostTime + deltaTime;
        if ((found && aimTime >= AIM_TIME) || lostTime >= KEEP_TIME)
            current = found;
        previous = found;
        for (Entry& entry : entries)
            entry.aimedAt = current && entry.id == current;
    }

    // Never dimmed, and with its name
    bool IsRevealed(const Entry& entry)
    {
        return entry.aimedAt || entry.locked;
    }

    bool ShowsAimDetails(const Entry& entry)
    {
        return ESP::declutter.aimDetails && entry.aimedAt;
    }

    // With the settings of this section
    EnemyParts GetParts(const Entry& entry, const ESP::AgentESPSection& section)
    {
        const float distance = ShowsAimDetails(entry) ? 0.0f : entry.distance;
        EnemyParts parts;
        parts.box = section.box.IsShownAt(distance);
        parts.healthBar = section.healthBar.IsShownAt(distance);
        parts.skeleton = section.skeleton.IsShownAt(distance);
        parts.name = ESP::revealAll ? section.name.enabled : section.name.IsShownAt(distance);
        parts.type = section.type.IsShownAt(distance);
        parts.health = section.health.IsShownAt(distance);
        parts.distance = ESP::revealAll ? section.distance.enabled : section.distance.IsShownAt(distance);
        return parts;
    }

    // Whether its box or health bar is missing because of the distance. The skeleton doesn't count: it always had a
    // distance, and there never was a dot beyond it.
    bool IsBodyTooFar(const Entry& entry)
    {
        const ESP::AgentESPSection& section = *entry.enemy.section;
        return (section.box.enabled && !entry.enemy.parts.box) || (section.healthBar.enabled && !entry.enemy.parts.healthBar);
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

    // Whether an enemy can be seen without its label, if it's in front of the camera
    bool HasBody(const Entry& entry)
    {
        const EnemyParts& parts = entry.enemy.parts;
        return entry.kind == Entry::Kind::Enemy && !entry.enemy.info->useFallback && (parts.box || parts.healthBar || parts.skeleton);
    }

    bool ShowsBody(const Entry& entry)
    {
        return HasBody(entry) && entry.enemy.hasBox;
    }

    void AddItemLines(Entry& entry)
    {
        std::string text = entry.name + " [" + DistanceText(entry.distance) + "]";
        if (!entry.note.empty())
            text += "\n" + entry.note;
        entry.lowerLines.push_back({ std::move(text), entry.color });
    }

    void AddEnemyLines(Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const EnemyParts& parts = enemy.parts;
        if (enemy.highlighted && Aimbot::settings.targetHighlightMarker)
            entry.upperLines.push_back({ std::string("[") + I18N::T("esp_locked") + "]", ImGui::GetColorU32(Aimbot::settings.targetHighlightColor) });

        const std::string health = std::string(I18N::T("ingame_hp")) + ": " + std::to_string(llround(enemy.health));
        // Nothing is between the texts above and below a dot, so fewer lines are enough
        if (AreLabelsArranged() && !HasBody(entry))
        {
            auto addLine = [&entry](const std::string& first, const std::string& second) {
                if (!first.empty() || !second.empty())
                    entry.upperLines.push_back({ first + (first.empty() || second.empty() ? "" : " ") + second, entry.color });
            };
            addLine(parts.name ? entry.name : "", parts.distance ? "[" + DistanceText(entry.distance) + "]" : "");
            addLine(parts.type ? GetEnemyTypeText(enemy.type) : "", parts.health ? health : "");
            return;
        }

        if (parts.name)
            entry.upperLines.push_back({ entry.name, entry.color });
        if (parts.type)
            entry.upperLines.push_back({ GetEnemyTypeText(enemy.type), entry.color });
        if (parts.distance)
            entry.lowerLines.push_back({ "[" + DistanceText(entry.distance) + "]", entry.color });
        if (parts.health)
            entry.lowerLines.push_back({ health, entry.color });
    }

    // ---- Details

    // The highest one gets the space for its label first, and the closer one if it's the same
    int GetRank(const Entry& entry)
    {
        int rank = (int)entry.importance * 10 + (entry.awake ? 5 : 0);
        if (entry.locked)
            rank += 400;
        if (entry.dimmed && !entry.locked)
            rank -= 1000; // everything else comes first
        return rank;
    }

    // Aiming at something or opening a door shouldn't make anything flash
    void SmoothOpacity(Entries& entries)
    {
        struct State
        {
            float opacity;
            unsigned lastFrame;
        };
        static std::unordered_map<const void*, State> states;
        static unsigned frame = 0;

        if (ESP::declutter.outOfReach != ESP::OutOfReach::Dimmed)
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
        for (Entry& entry : entries)
        {
            const bool revealed = IsRevealed(entry);
            entry.opacity = entry.dimmed && !revealed ? DIMMED_OPACITY : 1.0f;
            entry.rank = GetRank(entry);
            if (entry.kind == Entry::Kind::Enemy)
            {
                entry.enemy.parts = GetParts(entry, *entry.enemy.section);
                entry.dot = IsBodyTooFar(entry) && !ShowsBody(entry);
                if (entry.enemy.section->showInfo)
                    AddEnemyLines(entry);
            }
            else
            {
                const bool isFar = ESP::declutter.itemDots && !ESP::revealAll && entry.distance > ESP::declutter.itemDotDistance;
                entry.dot = isFar && !ShowsAimDetails(entry) && entry.importance != ESP::Importance::High;
                if (!entry.dot)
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

    // Where the texts are if nothing is in the way: the upper ones end at the first point, the lower ones start at the second
    void GetLabelAnchors(const Entry& entry, ImVec2& upper, ImVec2& lower)
    {
        const float gap = entry.dot ? DOT_RADIUS + 1.0f : 0.0f;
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

    // The one with its name
    EntryLabel& GetMainLabel(Entry& entry)
    {
        return entry.kind == Entry::Kind::Enemy ? entry.upperLabel : entry.lowerLabel;
    }

    const EntryLabel& GetMainLabel(const Entry& entry)
    {
        return entry.kind == Entry::Kind::Enemy ? entry.upperLabel : entry.lowerLabel;
    }

    void SetAnchor(EntryLabel& label, const Entry& entry, const app::Vector3& position, float gap)
    {
        bool behind;
        if (!GetScreenPosition(position, label.anchor, behind) || behind)
            label.anchor = entry.screenPos;
        label.anchor.y += gap;

        const app::Vector3 direction = Math::Vector3Sub(position, camera.position);
        const float level = std::sqrt(direction.x * direction.x + direction.z * direction.z);
        label.layoutAnchor = ImVec2(std::atan2(direction.x, direction.z) * camera.focalLength, -std::atan2(direction.y, level) * camera.focalLength + gap);
    }

    // An enemy never stands still, so its middle, its top and its bottom don't either. The labels only follow the head
    // exactly, and the rest slowly. All of it is in the level and not on the screen: at the side of the camera, a pixel
    // can be anything, and what is behind it has a place too.
    void FindLabelAnchors(Entries& entries)
    {
        struct State
        {
            float side, top, bottom; // from the head, in meters
            unsigned lastFrame;
        };
        static std::unordered_map<const void*, State> states;
        static unsigned frame = 0;
        if (!AreLabelsArranged())
        {
            states.clear();
            return;
        }

        frame++;
        const float part = 1.0f - std::exp(-ImGui::GetIO().DeltaTime / 0.25f);
        for (Entry& entry : entries)
        {
            const float gap = entry.dot ? DOT_RADIUS + 1.0f : 0.0f;
            if (entry.kind == Entry::Kind::Item)
            {
                SetAnchor(entry.lowerLabel, entry, entry.position, gap);
                continue;
            }

            const app::Vector3 toEntry = Math::Vector3Sub(entry.position, camera.position);
            const float level = (std::max)(std::sqrt(toEntry.x * toEntry.x + toEntry.z * toEntry.z), 0.01f);
            const app::Vector3 right(toEntry.z / level, 0.0f, -toEntry.x / level);
            float left = 0.0f, farRight = 0.0f, top = 0.0f, bottom = 0.0f;
            for (int i = 0; i < 64; i++)
            {
                if (entry.enemy.info->useFallback || !entry.enemy.info->hasBone[i])
                    continue;
                const app::Vector3 fromHead = Math::Vector3Sub(entry.enemy.pose->bones[i], entry.position);
                const float side = Math::DotProduct(fromHead, right);
                left = (std::min)(left, side);
                farRight = (std::max)(farRight, side);
                top = (std::max)(top, fromHead.y);
                bottom = (std::min)(bottom, fromHead.y);
            }

            const float side = (left + farRight) / 2.0f;
            State& state = states.try_emplace(entry.id, State{ side, top, bottom, frame }).first->second;
            state.side += (side - state.side) * part;
            state.top += (top - state.top) * part;
            state.bottom += (bottom - state.bottom) * part;
            state.lastFrame = frame;

            const app::Vector3 middle(entry.position.x + right.x * state.side, entry.position.y, entry.position.z + right.z * state.side);
            SetAnchor(entry.upperLabel, entry, app::Vector3(middle.x, middle.y + state.top, middle.z), -gap);
            SetAnchor(entry.lowerLabel, entry, app::Vector3(middle.x, middle.y + state.bottom, middle.z), gap);
        }
        std::erase_if(states, [](const auto& state) { return state.second.lastFrame != frame; });
    }

    ImVec2 GetSize(const std::vector<Line>& lines)
    {
        ImVec2 size;
        for (const Line& line : lines)
        {
            const ImVec2 lineSize = ImGui::CalcTextSize(line.text.c_str());
            size = ImVec2((std::max)(size.x, lineSize.x), size.y + lineSize.y);
        }
        return size;
    }

    // Where the label is if nothing is in the way
    void PlaceLabel(EntryLabel& label, const ImVec2& size, Align align)
    {
        const float top = align == Align::Above ? -size.y : 0.0f;
        label.size = size;
        label.pos = ImVec2(label.anchor.x - size.x / 2.0f, label.anchor.y + top);

        // Far up or down, it takes a bigger turn to get from one side of the label to the other
        const float width = size.x / (std::max)(std::cos(label.layoutAnchor.y / camera.focalLength), 0.2f);
        label.layout.pos = ImVec2(label.layoutAnchor.x - width / 2.0f, label.layoutAnchor.y + top);
        label.layout.size = ImVec2(width, size.y);
    }

    void PlaceMainLabel(Entry& entry, const ImVec2& size)
    {
        PlaceLabel(GetMainLabel(entry), size, entry.kind == Entry::Kind::Enemy ? Align::Above : Align::Below);
    }

    std::vector<Line>& GetMainLines(Entry& entry)
    {
        return entry.kind == Entry::Kind::Enemy ? entry.upperLines : entry.lowerLines;
    }

    // ---- Combined labels

    // "3x Striker, Shooter [24-60m]" or "Ammo Pack x2, MediPack [18m]". The most important ones are first.
    std::vector<std::string> GetCombinedText(const std::vector<Entry*>& members)
    {
        struct Type
        {
            const std::string* name;
            int count;
            ESP::Importance importance;
        };
        const bool isEnemy = members.front()->kind == Entry::Kind::Enemy;
        bool showName = !isEnemy, showDistance = !isEnemy;
        float closest = members.front()->distance, farthest = closest;
        std::vector<Type> types;
        for (const Entry* member : members)
        {
            const std::string& name = member->shortName.empty() ? member->name : member->shortName;
            auto type = std::find_if(types.begin(), types.end(), [&](const Type& type) { return *type.name == name; });
            if (type == types.end())
                type = types.insert(type, { &name, 0, member->importance });
            type->count++;
            showName |= member->enemy.parts.name;
            showDistance |= member->enemy.parts.distance;
            closest = (std::min)(closest, member->distance);
            farthest = (std::max)(farthest, member->distance);
        }
        std::sort(types.begin(), types.end(), [](const Type& lhs, const Type& rhs) {
            return lhs.importance != rhs.importance ? lhs.importance > rhs.importance : lhs.count != rhs.count ? lhs.count > rhs.count : *lhs.name < *rhs.name;
        });

        constexpr size_t MAX_LINE = 36, MAX_LINES = 2;
        std::vector<std::string> lines(1);
        size_t left = members.size();
        if (!showName)
            lines.back() = std::to_string(left) + "x";
        else
            for (const Type& type : types)
            {
                std::string part = *type.name;
                if (type.count > 1)
                    part = isEnemy ? std::to_string(type.count) + "x " + part : part + " x" + std::to_string(type.count);
                if (!lines.back().empty())
                {
                    const bool fits = lines.back().size() + part.size() + 2 <= MAX_LINE;
                    if (!fits && lines.size() == MAX_LINES)
                    {
                        lines.back() += " +" + std::to_string(left);
                        break;
                    }
                    lines.back() += fits ? ", " : ",";
                    if (!fits)
                        lines.emplace_back();
                }
                lines.back() += part;
                left -= type.count;
            }
        if (showDistance)
        {
            const std::string first = DistanceText(closest), last = DistanceText(farthest);
            lines.back() += (lines.back().empty() ? "[" : " [") + (first == last ? "" : std::to_string(llround(closest)) + "-") + last + "]";
        }
        return lines;
    }

    // Enemies whose labels would cover each other get one label together, and so do items, if they are also about equally
    // far away: nobody could tell what "Striker, Shooter [11-32m]" belongs to. It's the label of the closest of them.
    // Important enemies are only combined with others of the same name, and important items never are.
    // What is aimed at has its own label on top of that, and nothing else changes.
    void CombineLabels(Entries& entries)
    {
        struct State
        {
            const void* leader = nullptr;
            ImVec2 size; // of its own label, without what is added while it's aimed at
            float apartTime = 0.0f; // how long its label hasn't been in the way of the leader's
            unsigned lastFrame = 0;
        };
        using Group = std::vector<Entry*>; // the first one is the leader
        static std::unordered_map<const void*, State> states;
        static unsigned frame = 0;
        if (ESP::declutter.overlap != ESP::Overlap::Combine)
        {
            states.clear();
            return;
        }
        frame++;

        static std::vector<std::pair<float, Entry*>> candidates;
        candidates.clear();
        for (Entry& entry : entries)
        {
            const bool isImportantItem = entry.kind == Entry::Kind::Item && entry.importance == ESP::Importance::High;
            if (isImportantItem || entry.locked || !entry.note.empty() || GetMainLines(entry).empty())
                continue;
            ImVec2 size = GetSize(GetMainLines(entry));
            // Aiming at something doesn't change the groups
            if (entry.aimedAt)
            {
                const auto known = states.find(entry.id);
                if (known == states.end())
                    continue;
                size = known->second.size;
            }
            PlaceMainLabel(entry, size);
            // Two that are almost equally far away shouldn't take turns as the leader
            State& state = states[entry.id];
            candidates.push_back({ entry.distance * (state.leader == entry.id ? 0.8f : 1.0f), &entry });
            state.size = size;
            state.lastFrame = frame;
        }
        std::erase_if(states, [](const auto& state) { return state.second.lastFrame != frame; });
        std::stable_sort(candidates.begin(), candidates.end(), [](const auto& lhs, const auto& rhs) { return lhs.first < rhs.first; });

        // Labels are only separated again when there is some space between them, or they would do both all the time
        auto overlaps = [](const Entry& a, const Entry& b, float margin) { return LabelLayout::Overlaps(GetMainLabel(a).layout, GetMainLabel(b).layout, camera.fullTurn, margin); };
        const float leaveMargin = ImGui::GetFontSize();
        constexpr float LEAVE_TIME = 0.5f;
        const float deltaTime = ImGui::GetIO().DeltaTime;
        std::vector<Group> groups;
        for (const auto& [distance, entry] : candidates)
        {
            State& state = states[entry->id];
            Group* found = nullptr;
            for (Group& group : groups)
            {
                const Entry& leader = *group.front();
                if (leader.kind != entry->kind || leader.dimmed != entry->dimmed)
                    continue;
                const bool isImportant = leader.importance == ESP::Importance::High || entry->importance == ESP::Importance::High;
                if (isImportant && leader.shortName != entry->shortName)
                    continue;
                const bool wasThere = state.leader == leader.id;
                const float maxApart = (std::max)(leader.distance * COMBINE_DISTANCE, MIN_COMBINE_DISTANCE) * (wasThere ? 1.4f : 1.0f);
                if (std::abs(entry->distance - leader.distance) > maxApart)
                    continue;
                bool belongs = overlaps(leader, *entry, wasThere ? leaveMargin : 0.0f);
                if (wasThere)
                {
                    state.apartTime = belongs ? 0.0f : state.apartTime + deltaTime;
                    belongs |= state.apartTime < LEAVE_TIME && overlaps(leader, *entry, leaveMargin * 4.0f);
                }
                if (belongs && (!found || wasThere))
                    found = &group;
            }
            if (!found)
                found = &groups.emplace_back();
            found->push_back(entry);
            if (state.leader != found->front()->id)
                state.apartTime = 0.0f;
            state.leader = found->front()->id;
        }

        for (const Group& group : groups)
        {
            if (group.size() < 2)
                continue;
            Entry& leader = *group.front();
            if (!leader.aimedAt)
            {
                const std::vector<std::string> texts = GetCombinedText(group);
                leader.upperLines.clear();
                leader.lowerLines.clear();
                for (const std::string& text : texts)
                    GetMainLines(leader).push_back({ text, leader.color });
            }
            for (Entry* member : group)
            {
                leader.rank = (std::max)(leader.rank, member->rank);
                member->dot |= !ShowsBody(*member);
                if (member == &leader || member->aimedAt)
                    continue;
                member->upperLines.clear();
                member->lowerLines.clear();
                member->combined = true;
            }
        }
    }

    void ArrangeLabels(Entries& entries)
    {
        if (!AreLabelsArranged())
            return;

        static LabelLayout layout;
        static std::vector<LabelLayout::Label> labels;
        static std::vector<EntryLabel*> owners;
        labels.clear();
        owners.clear();
        auto add = [](const Entry& entry, EntryLabel& entryLabel, const void* id, float maxMove) {
            LabelLayout::Label& label = labels.emplace_back(entryLabel.layout);
            label.id = id;
            label.maxMove = maxMove;
            label.priority = entry.rank;
            label.onTop = entry.aimedAt;
            label.distance = entry.distance;
            owners.push_back(&entryLabel);
        };
        for (Entry& entry : entries)
        {
            entry.arranged = true;
            if (!GetMainLines(entry).empty())
            {
                PlaceMainLabel(entry, GetSize(GetMainLines(entry)));
                add(entry, GetMainLabel(entry), entry.id, MAX_LABEL_MOVE * G::viewSize.y);
            }
            // Below an enemy. Without a name, nobody could tell what it belongs to if it was further away.
            if (entry.kind == Entry::Kind::Enemy && !entry.lowerLines.empty())
            {
                PlaceLabel(entry.lowerLabel, GetSize(entry.lowerLines), Align::Below);
                add(entry, entry.lowerLabel, static_cast<const char*>(entry.id) + 1, ImGui::GetFontSize());
            }
        }

        LabelLayout::Options options;
        options.fullTurn = camera.fullTurn;
        options.deltaTime = ImGui::GetIO().DeltaTime;
        layout.Arrange(labels, options);

        for (size_t i = 0; i < labels.size(); i++)
        {
            owners[i]->visible = labels[i].visible;
            owners[i]->offset = labels[i].offset;
        }
        for (Entry& entry : entries)
        {
            if (!GetMainLines(entry).empty() && !GetMainLabel(entry).visible)
            {
                entry.lowerLabel.visible = false;
                entry.dot |= !ShowsBody(entry);
            }
        }
    }

    // ---- Drawing

    void DrawLines(const std::vector<Line>& lines, const EntryLabel& label, const Entry& entry)
    {
        if (!label.visible)
            return;
        ImVec2 pos(label.pos.x + label.size.x / 2.0f, label.pos.y + label.offset);
        for (const Line& line : lines)
            pos.y += DrawLabel(pos, Fade(line.color, entry.opacity), FadeOutline(entry.outlineColor, entry.opacity), line.text);
    }

    void DrawTexts(const Entry& entry)
    {
        if (entry.arranged)
        {
            DrawLines(entry.upperLines, entry.upperLabel, entry);
            DrawLines(entry.lowerLines, entry.lowerLabel, entry);
            return;
        }

        const ImU32 outlineColor = FadeOutline(entry.outlineColor, entry.opacity);
        ImVec2 upper, lower;
        GetLabelAnchors(entry, upper, lower);
        for (auto line = entry.upperLines.rbegin(); line != entry.upperLines.rend(); ++line)
            upper.y -= DrawLabel(upper, Fade(line->color, entry.opacity), outlineColor, line->text, Align::Above);
        for (const Line& line : entry.lowerLines)
            lower.y += DrawLabel(lower, Fade(line.color, entry.opacity), outlineColor, line.text);
    }

    // From a label that was moved away to what it belongs to, if there is no other label in between
    void DrawLabelLine(const Entries& entries, const Entry& entry)
    {
        const EntryLabel& label = GetMainLabel(entry);
        if (!entry.arranged || !label.visible)
            return;
        const ImVec2 target = entry.kind == Entry::Kind::Item ? entry.screenPos : label.anchor;
        const float top = label.pos.y + label.offset;
        const float bottom = top + label.size.y;
        const float start = bottom < target.y ? bottom : top;
        if (std::abs(label.offset) < label.size.y * 0.5f || (top <= target.y && target.y <= bottom))
            return;
        const float lineTop = (std::min)(start, target.y), lineBottom = (std::max)(start, target.y);
        for (const Entry& other : entries)
        {
            for (const EntryLabel* inTheWay : { &other.upperLabel, &other.lowerLabel })
            {
                const float otherTop = inTheWay->pos.y + inTheWay->offset;
                if (inTheWay != &label && inTheWay->visible && inTheWay->pos.x < target.x && target.x < inTheWay->pos.x + inTheWay->size.x
                    && otherTop < lineBottom && lineTop < otherTop + inTheWay->size.y)
                    return;
            }
        }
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
            DrawLabel(ImVec2(fillTopRight.x - (section.healthBarThickness / 2), fillTopRight.y), Fade(section.healthBarTextColor, entry.opacity),
                FadeOutline(section.healthBarTextOutlineColor, entry.opacity), std::to_string(llround(enemy.health)), Align::Above);
        }
    }

    // The settings depend on the visibility of each limb
    void DrawSkeleton(const Entry& entry)
    {
        const Enemy::EnemyInfo& info = *entry.enemy.info;
        const Enemy::RenderFrame::Pose& pose = *entry.enemy.pose;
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
                if (GetParts(entry, section).skeleton
                    && GetBoneScreenPosition(pose, (int)fromBone, fromPos) && GetBoneScreenPosition(pose, (int)bones[i], toPos))
                    ImGui::GetBackgroundDrawList()->AddLine(fromPos, toPos, Fade(section.skeletonColor, entry.opacity), section.skeletonThickness);

                fromBone = bones[i];
                from = to;
            }
        }
    }

    void DrawEntry(const Entry& entry)
    {
        const bool isEnemy = entry.kind == Entry::Kind::Enemy;
        const EnemyDetails& enemy = entry.enemy;
        if (isEnemy && enemy.parts.box && enemy.hasBox)
            DrawBox(entry);
        if (isEnemy && enemy.parts.healthBar && enemy.hasBox)
            DrawHealthBar(entry);
        if (!entry.arranged)
            DrawTexts(entry);
        if (isEnemy)
            DrawSkeleton(entry);
        if (entry.dot)
            DrawDot(entry);
    }

    void Draw(const Entries& entries)
    {
        for (const Entry& entry : entries)
            DrawLabelLine(entries, entry);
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
            float circleRadius = (tanf(radAimbotFOV / 2.0f) / tanf(hFOVRad / 2.0f)) * (G::viewSize.x / 2.0f);
            ImGui::GetBackgroundDrawList()->AddCircle(GetViewCenter(), circleRadius, ImGui::GetColorU32(Aimbot::settings.aimFovColor));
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

    const std::shared_ptr<const Enemy::RenderFrame> frame = Enemy::renderFrame.load(); // the entries point into it
    if (!frame)
        return;
    G::renderViewMatrix = frame->viewMatrix;
    FindView();

    static Entries entries;
    entries.clear();
    if (ESP::enemyESP.toggleKey.isToggled())
        CollectEnemies(entries, *frame);
    if (ESP::worldESPToggleKey.isToggled())
        CollectItems(entries);
    // Nothing in the black bars
    ImGui::GetBackgroundDrawList()->PushClipRect(G::viewPos, ImVec2(G::viewPos.x + G::viewSize.x, G::viewPos.y + G::viewSize.y));
    ImGui::PushFont(G::espFont);
    FindFocus(entries);
    ApplyDetail(entries);
    SmoothOpacity(entries);
    FindLabelAnchors(entries);
    CombineLabels(entries);
    ArrangeLabels(entries);
    std::erase_if(entries, [](const Entry& entry) { return entry.behind; });
    Draw(entries);
    ImGui::PopFont();

    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays
    }
    ImGui::GetBackgroundDrawList()->PopClipRect();
}

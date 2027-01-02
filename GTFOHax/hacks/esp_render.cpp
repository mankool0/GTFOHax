#include "esp_render.h"
#include "globals.h"
#include "hacks/aimbot.h"
#include "hacks/enemy.h"
#include "hacks/esp.h"
#include "i18n/i18n.h"
#include "utils/math.h"
#include <helpers.h>
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>
#include <string>
#include <unordered_map>
#include <vector>

// Everything the ESP shows goes through one list. Collect* add what is on the screen and in range, in the order it is
// drawn in. FindFocus and ApplyDetail decide how much of it is shown.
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
        bool state = false;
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
        ImU32 plateColor = 0; // behind the text, for what has to stand out
        float outlineOpacity = 1.0f;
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
        std::string note; // shown below the name
        float distance = 0.0f;
        ImVec2 screenPos;
        ImU32 color = 0;
        ImU32 outlineColor = 0;
        bool alwaysNamed = false; // never only a dot
        bool aimedAt = false; // for a moment already, so looking around doesn't change anything
        bool locked = false;  // the aimbot's target
        bool dimmed = false;  // because it's out of reach
        EnemyDetails enemy;   // only for enemies

        bool dot = false;
        float opacity = 1.0f;

        // The texts, from top to bottom. The upper ones end at the top of an enemy's box, the lower ones start at its
        // bottom. Items only have lower ones.
        std::vector<Line> upperLines;
        std::vector<Line> lowerLines;
    };

    using Entries = std::vector<Entry>;

    // What makes the screen less crowded. These values work well in all levels, so they aren't settings.
    constexpr float FOCUS_RADIUS = 0.08f; // what counts as aimed at, as a part of the screen height
    constexpr float DIMMED_OPACITY = 0.65f;

    // Something right next to the camera would be far outside of the screen, and stretch the box and the skeleton
    constexpr float MIN_DEPTH = 0.3f;

    // ---- Items

    bool IsInRange(const ESP::WorldESPItem& settings, float distance)
    {
        return settings.enabled && (ESP::revealAll || distance <= settings.renderDistance);
    }

    // Returns false if nothing can be shown there. Objects without a position are at the origin.
    bool GetPlace(const app::Vector3& position, ImVec2& screenPos)
    {
        return (position.x != 0.0f || position.y != 0.0f || position.z != 0.0f) && Math::WorldToScreen(position, screenPos);
    }

    Entry& AddItem(Entries& entries, const void* id, const ESP::WorldESPItem& settings, const ImVec2& screenPos, float distance, std::string name)
    {
        Entry& entry = entries.emplace_back();
        entry.id = id;
        entry.name = std::move(name);
        entry.distance = distance;
        entry.screenPos = screenPos;
        entry.color = ImGui::GetColorU32(settings.renderColor);
        entry.outlineColor = ImGui::GetColorU32(settings.outlineColor);
        entry.alwaysNamed = settings.alwaysNamed;
        return entry;
    }

    // Without a code, the item's name is used to find its settings. The terminal key is the name players see on
    // terminals, if it has one.
    template <typename T>
    void AddPickup(Entries& entries, const T& item, std::string code = "", const std::string& terminalKey = "")
    {
        if (!item.pickupItem || item.state.status != app::ePickupItemStatus__Enum::PlacedInLevel)
            return;

        ImVec2 screenPos;
        if (!GetPlace(item.state.placement.position, screenPos))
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
            AddItem(entries, item.pickupItem, ESP::WorldESPItem(), screenPos, item.distance, name);
#endif
            return;
        }

        if (!IsInRange(*settings->second, item.distance))
            return;

        if (code == "Partial Decoder" || code == "Personnel ID")
            name = code;
        else if (!terminalKey.empty())
            name = terminalKey;
        AddItem(entries, item.pickupItem, *settings->second, screenPos, item.distance, std::move(name));
    }

    // getName is only called if the object is shown
    template <typename F>
    Entry* AddObject(Entries& entries, const void* id, const ESP::WorldESPItem& settings, const app::Vector3& position, float distance, F getName)
    {
        ImVec2 screenPos;
        if (!GetPlace(position, screenPos) || !IsInRange(settings, distance))
            return nullptr;
        return &AddItem(entries, id, settings, screenPos, distance, getName());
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
                Entry* entry = AddObject(entries, item.terminalItem, settings, terminal.m_position, item.distance,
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
                    AddObject(entries, item.hsuItem, settings, item.position, item.distance, [&] { return il2cppi_to_string(item.hsuItem->fields.m_itemKey); });
        }
        {
            std::lock_guard lock(G::worldBulkheadMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["Bulkhead"];
            for (const auto& item : ESP::worldBulkheadDCs)
                AddObject(entries, item.bulkheadDC, settings, item.position, item.distance, [&] { return il2cppi_to_string(item.bulkheadDC->fields.m_itemKey); });
        }
        {
            std::lock_guard lock(G::worldSecurityDoorMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["Security Door"];
            for (const auto& item : ESP::worldSecurityDoors)
            {
                if (item.isOpen())
                    continue;
                if (Entry* entry = AddObject(entries, item.door, settings, item.position, item.distance, [&] { return item.name; }))
                    entry->note = item.need;
            }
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

    // Shown differently because of that
    bool IsOutOfReach(const Enemy::EnemyInfo& info)
    {
        return ESP::enemyESP.outOfReach != ESP::OutOfReach::Normal && !ESP::revealAll && info.location.known && !info.location.reachable;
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
        if (!Math::WorldToScreen(position, headPos))
            return;

        const app::eEnemyType__Enum type = info.enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField;
        const bool locked = Aimbot::settings.toggleKey.isToggled() && Aimbot::IsLockedTarget(info.enemyAgent);
        const bool outOfReach = !locked && IsOutOfReach(info);
        if (outOfReach && ESP::enemyESP.outOfReach == ESP::OutOfReach::Hidden)
            return;

        Entry& entry = entries.emplace_back();
        entry.kind = Entry::Kind::Enemy;
        entry.id = info.enemyAgent;
        entry.name = GetEnemyName(info);
        entry.distance = info.distance;
        entry.screenPos = headPos;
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

    // Outlines are more transparent than what they are around. With the same opacity, only a dark smudge would be left of
    // a text.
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

    // Everything that is turned on, at any distance
    bool ShowsAllDetails(const Entry& entry)
    {
        return entry.locked || (ESP::enemyESP.aimDetails && entry.aimedAt);
    }

    // With the settings of this section
    EnemyParts GetParts(const Entry& entry, const ESP::AgentESPSection& section)
    {
        const float distance = ESP::revealAll || ShowsAllDetails(entry) ? 0.0f : entry.distance;
        EnemyParts parts;
        parts.box = section.box.IsShownAt(distance);
        parts.healthBar = section.healthBar.IsShownAt(distance);
        parts.skeleton = section.skeleton.IsShownAt(distance);
        parts.name = section.name.IsShownAt(distance);
        parts.type = section.type.IsShownAt(distance);
        parts.health = section.health.IsShownAt(distance);
        parts.distance = section.distance.IsShownAt(distance);
        parts.state = section.state.IsShownAt(distance);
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

    // Whether an enemy can be seen without its texts
    bool ShowsBody(const Entry& entry)
    {
        const EnemyParts& parts = entry.enemy.parts;
        return entry.enemy.hasBox && (parts.box || parts.healthBar || parts.skeleton);
    }

    void AddItemLines(Entry& entry)
    {
        std::string text = entry.name + " [" + DistanceText(entry.distance) + "]";
        if (!entry.note.empty())
            text += "\n" + entry.note;
        entry.lowerLines.push_back({ std::move(text), entry.color });
    }

    // Black or white, whichever can be read better on this color
    ImU32 GetTextColorOn(const ImVec4& color)
    {
        const float brightness = 0.2126f * color.x * color.x + 0.7152f * color.y * color.y + 0.0722f * color.z * color.z;
        return brightness > 0.18f ? IM_COL32_BLACK : IM_COL32_WHITE;
    }

    Line GetStateLine(const char* key, const ESP::StateLook& look, float distance)
    {
        const ImU32 color = ImGui::GetColorU32(look.color);
        if (look.plate.IsShownAt(distance))
            return { I18N::T(key), GetTextColorOn(look.color), color, 0.0f };
        return { I18N::T(key), color, 0, look.color.w };
    }

    Line GetStateLine(EnemyState::State state, float distance)
    {
        using EnemyState::State;
        const ESP::AgentESP& esp = ESP::enemyESP;
        switch (state)
        {
        case State::Asleep: return GetStateLine("ingame_asleep", esp.asleep, distance);
        case State::Noticing: return GetStateLine("ingame_noticing", esp.noticing, distance);
        case State::Awake: return GetStateLine("ingame_awake", esp.awake, distance);
        case State::Patrolling: return GetStateLine("ingame_patrolling", esp.patrolling, distance);
        case State::Feelers: return GetStateLine("ingame_feelers", esp.feelers, distance);
        case State::Screaming: return GetStateLine("ingame_screaming", esp.screaming, distance);
        default: return {};
        }
    }

    void AddEnemyLines(Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const EnemyParts& parts = enemy.parts;
        // Above everything else, so nothing else moves
        if (parts.state && enemy.pose->state != EnemyState::State::Unknown)
            entry.upperLines.push_back(GetStateLine(enemy.pose->state, entry.distance));
        if (enemy.highlighted && Aimbot::settings.targetHighlightMarker)
            entry.upperLines.push_back({ std::string("[") + I18N::T("esp_locked") + "]", ImGui::GetColorU32(Aimbot::settings.targetHighlightColor) });

        const std::string health = std::string(I18N::T("ingame_hp")) + ": " + std::to_string(llround(enemy.health));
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

        if (ESP::enemyESP.outOfReach != ESP::OutOfReach::Dimmed)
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
            if (entry.kind == Entry::Kind::Enemy)
            {
                entry.enemy.parts = GetParts(entry, *entry.enemy.section);
                entry.dot = IsBodyTooFar(entry) && !ShowsBody(entry);
                if (entry.enemy.section->showInfo)
                    AddEnemyLines(entry);
            }
            else
            {
                const bool isFar = ESP::itemDots && !ESP::revealAll && entry.distance > ESP::itemDotDistance;
                entry.dot = isFar && !entry.aimedAt && !entry.alwaysNamed;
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
        // The copies that make up the outline are on top of each other, so each one has to be more transparent than it
        const float outlineOpacity = (outlineColor >> IM_COL32_A_SHIFT) / 255.0f;
        const ImU32 copyColor = Fade(outlineColor | IM_COL32_A_MASK, 1.0f - std::sqrt(1.0f - outlineOpacity));
        for (const ImVec2& offset : { ImVec2(1, 1), ImVec2(-1, -1), ImVec2(1, -1), ImVec2(-1, 1),
                 ImVec2(1, 0), ImVec2(-1, 0), ImVec2(0, 1), ImVec2(0, -1) })
            drawList->AddText(ImVec2(topLeft.x + offset.x, topLeft.y + offset.y), copyColor, text.c_str());
        drawList->AddText(topLeft, color, text.c_str());
        return size.y;
    }

    // Behind a text that ends at this position
    void DrawPlate(const ImVec2& pos, ImU32 color, const std::string& text)
    {
        const ImVec2 size = ImGui::CalcTextSize(text.c_str());
        const float halfWidth = size.x / 2 + 4.0f;
        ImGui::GetBackgroundDrawList()->AddRectFilled(ImVec2(pos.x - halfWidth, pos.y - size.y), ImVec2(pos.x + halfWidth, pos.y), color, 3.0f);
    }

    // Where the texts are: the upper ones end at the first point, the lower ones start at the second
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

    // ---- Drawing

    void DrawTexts(const Entry& entry)
    {
        const ImU32 outlineColor = FadeOutline(entry.outlineColor, entry.opacity);
        ImVec2 upper, lower;
        GetLabelAnchors(entry, upper, lower);
        for (auto line = entry.upperLines.rbegin(); line != entry.upperLines.rend(); ++line)
        {
            if (line->plateColor)
                DrawPlate(upper, Fade(line->plateColor, entry.opacity), line->text);
            upper.y -= DrawLabel(upper, Fade(line->color, entry.opacity), Fade(outlineColor, line->outlineOpacity), line->text, Align::Above);
        }
        for (const Line& line : entry.lowerLines)
            lower.y += DrawLabel(lower, Fade(line.color, entry.opacity), outlineColor, line.text);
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
        // A full bar is as tall as the box, with the outline around it
        const ImVec2 topLeft(enemy.boxMin.x - (section.healthBarThickness + 4.0f), enemy.boxMin.y - 1);
        const ImVec2 bottomRight(enemy.boxMin.x - 2, enemy.boxMax.y + 1);
        const ImVec2 fillTopLeft(topLeft.x + 1, enemy.boxMax.y - (height - 2) * ratio - 2.0f);
        const ImVec2 fillBottomRight(bottomRight.x - 1, enemy.boxMax.y);
        // Green when full, yellow at half, red when almost dead
        const ImVec4 color((std::min)((2.0f * (100 - (ratio * 100.0f))) / 100.0f, 1.0f), (std::min)((2.0f * (ratio * 100.0f)) / 100.0f, 1.0f), 0.0f, 1.0f);

        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRect(topLeft, bottomRight, FadeOutline(IM_COL32_BLACK, entry.opacity));
        drawList->AddRectFilled(fillTopLeft, fillBottomRight, Fade(color, entry.opacity));

        if (section.healthBarText && (ratio != 1.0f || section.healthBarTextFull))
        {
            DrawLabel(ImVec2(fillBottomRight.x - (section.healthBarThickness / 2), fillTopLeft.y), Fade(section.healthBarTextColor, entry.opacity),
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
        DrawTexts(entry);
        if (isEnemy)
            DrawSkeleton(entry);
        if (entry.dot)
            DrawDot(entry);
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
    ImGui::PushFont(G::espFont, (float)std::clamp(ESP::textSize, ESP::MIN_TEXT_SIZE, ESP::MAX_TEXT_SIZE));
    FindFocus(entries);
    ApplyDetail(entries);
    SmoothOpacity(entries);
    for (const Entry& entry : entries)
        DrawEntry(entry);
    ImGui::PopFont();

    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays
    }
    ImGui::GetBackgroundDrawList()->PopClipRect();
}

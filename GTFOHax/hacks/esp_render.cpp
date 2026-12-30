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
#include <vector>

// Everything the ESP shows goes through one list: Collect* add what is in range and on screen, in the order it is
// drawn in, and Draw draws it. Decisions that depend on what else there is belong in between.
namespace
{
    struct EnemyDetails
    {
        Enemy::EnemyInfo* info = nullptr;
        const ESP::AgentESPSection* section = nullptr;
        app::eEnemyType__Enum type = app::eEnemyType__Enum::Standard;
        float health = 0.0f;
        float healthMax = 0.0f;
        ImVec2 boxMin, boxMax;
        bool hasBox = false; // without bones, both corners are the position of the head
        bool locked = false; // the aimbot's target
    };

    struct Entry
    {
        enum class Kind
        {
            Enemy,
            Item,
        };

        Kind kind = Kind::Item;
        std::string name;
        std::string note; // shown below the name
        float distance = 0.0f;
        ImVec2 screenPos;
        ImU32 color = 0;
        ImU32 outlineColor = 0;
        EnemyDetails enemy; // only for enemies
    };

    using Entries = std::vector<Entry>;

    std::string DistanceText(float distance)
    {
        return "[" + std::to_string(llround(distance)) + "m]";
    }

    // ---- Items

    bool IsInRange(const ESP::WorldESPItem& settings, float distance)
    {
        return settings.enabled && distance <= settings.renderDistance;
    }

    // Objects without a position are at the origin
    bool GetScreenPosition(const app::Vector3& position, ImVec2& screenPos)
    {
        if (position.x == 0.0f && position.y == 0.0f && position.z == 0.0f)
            return false;
        return Math::WorldToScreen(position, screenPos);
    }

    Entry& AddItem(Entries& entries, const ESP::WorldESPItem& settings, const ImVec2& screenPos, float distance, std::string name)
    {
        Entry& entry = entries.emplace_back();
        entry.name = std::move(name);
        entry.distance = distance;
        entry.screenPos = screenPos;
        entry.color = ImGui::GetColorU32(settings.renderColor);
        entry.outlineColor = ImGui::GetColorU32(settings.outlineColor);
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
        if (!GetScreenPosition(item.state.placement.position, screenPos))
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
            AddItem(entries, ESP::WorldESPItem(), screenPos, item.distance, name);
#endif
            return;
        }

        if (!IsInRange(*settings->second, item.distance))
            return;

        if (code == "Partial Decoder" || code == "Personnel ID")
            name = code;
        else if (!terminalKey.empty())
            name = terminalKey;
        AddItem(entries, *settings->second, screenPos, item.distance, std::move(name));
    }

    // getName is only called if the object is shown
    template <typename F>
    Entry* AddObject(Entries& entries, const ESP::WorldESPItem& settings, const app::Vector3& position, float distance, F getName)
    {
        ImVec2 screenPos;
        if (!IsInRange(settings, distance) || !GetScreenPosition(position, screenPos))
            return nullptr;
        return &AddItem(entries, settings, screenPos, distance, getName());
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
                Entry* entry = AddObject(entries, settings, terminal.m_position, item.distance,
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
                    AddObject(entries, settings, item.position, item.distance, [&] { return il2cppi_to_string(item.hsuItem->fields.m_itemKey); });
        }
        {
            std::lock_guard lock(G::worldBulkheadMtx);
            const ESP::WorldESPItem& settings = *ESP::espItemsMap["Bulkhead"];
            for (const auto& item : ESP::worldBulkheadDCs)
                AddObject(entries, settings, item.position, item.distance, [&] { return il2cppi_to_string(item.bulkheadDC->fields.m_itemKey); });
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

    void AddEnemy(Entries& entries, Enemy::EnemyInfo& info)
    {
        const ESP::AgentESPSection& section = info.visible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;
        if (!info.enemyAgent->fields.m_alive || !section.show || info.distance > section.renderDistance)
            return;

        const Enemy::Bone* head = info.useFallback ? &info.fallbackBone : info.getBone(app::HumanBodyBones__Enum::Head);
        ImVec2 headPos;
        if (!head || !Math::WorldToScreen(head->position, headPos))
            return;

        Entry& entry = entries.emplace_back();
        entry.kind = Entry::Kind::Enemy;
        entry.name = GetEnemyName(info);
        entry.distance = info.distance;
        entry.screenPos = headPos;
        entry.color = ImGui::GetColorU32(section.textColor);
        entry.outlineColor = ImGui::GetColorU32(section.textOutlineColor);

        EnemyDetails& enemy = entry.enemy;
        enemy.info = &info;
        enemy.section = &section;
        enemy.type = info.enemyAgent->fields.EnemyData->fields._EnemyType_k__BackingField;
        const auto* damage = reinterpret_cast<app::Dam_SyncedDamageBase*>(info.enemyAgent->fields.Damage);
        enemy.health = damage->fields._Health_k__BackingField;
        enemy.healthMax = damage->fields._HealthMax_k__BackingField;
        enemy.boxMin = enemy.boxMax = headPos;
        enemy.hasBox = !info.useFallback && GetBox(info, enemy.boxMin, enemy.boxMax);
        enemy.locked = Aimbot::settings.targetHighlight && Aimbot::settings.toggleKey.isToggled() && Aimbot::IsLockedTarget(info.enemyAgent);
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

    // ---- Drawing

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

    void DrawItem(const Entry& entry)
    {
        std::string text = entry.name + " " + DistanceText(entry.distance);
        if (!entry.note.empty())
            text += "\n" + entry.note;
        DrawLabel(entry.screenPos, entry.color, entry.outlineColor, text);
    }

    void DrawBox(const EnemyDetails& enemy)
    {
        const ImVec2& boxMin = enemy.boxMin;
        const ImVec2& boxMax = enemy.boxMax;
        const ImU32 color = ImGui::GetColorU32(enemy.locked ? Aimbot::settings.targetHighlightColor : enemy.section->boxesColor);
        const ImU32 outlineColor = ImGui::GetColorU32(enemy.section->boxesOutlineColor);
        ImDrawList* drawList = ImGui::GetBackgroundDrawList();
        drawList->AddRect(ImVec2(boxMin.x - 1.0f, boxMin.y - 1.0f), ImVec2(boxMax.x + 1.0f, boxMax.y + 1.0f), outlineColor);
        drawList->AddRect(ImVec2(boxMin.x + 1.0f, boxMin.y + 1.0f), ImVec2(boxMax.x - 1.0f, boxMax.y - 1.0f), outlineColor);
        drawList->AddRect(boxMin, boxMax, color);
    }

    void DrawHealthBar(const EnemyDetails& enemy)
    {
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
        drawList->AddRect(bottomLeft, topRight, IM_COL32_BLACK);
        drawList->AddRectFilled(fillBottomLeft, fillTopRight, ImGui::GetColorU32(color));

        if (section.healthBarText && (ratio != 1.0f || section.healthBarTextFull))
            DrawLabel(ImVec2(fillTopRight.x - (section.healthBarThickness / 2), fillTopRight.y), ImGui::GetColorU32(section.healthBarTextColor),
                ImGui::GetColorU32(section.healthBarTextOutlineColor), std::to_string(llround(enemy.health)), Align::Above);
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

    void DrawEnemyInfo(const Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        const ESP::AgentESPSection& section = *enemy.section;
        const float center = (enemy.boxMin.x + enemy.boxMax.x) / 2.0f;

        // From the top of the box upward
        float y = enemy.boxMin.y;
        if (section.showType)
            y -= DrawLabel(ImVec2(center, y), entry.color, entry.outlineColor, GetEnemyTypeText(enemy.type), Align::Above);
        if (section.showName)
            y -= DrawLabel(ImVec2(center, y), entry.color, entry.outlineColor, entry.name, Align::Above);
        if (enemy.locked && Aimbot::settings.targetHighlightMarker)
            DrawLabel(ImVec2(center, y), ImGui::GetColorU32(Aimbot::settings.targetHighlightColor), entry.outlineColor,
                std::string("[") + I18N::T("esp_locked") + "]", Align::Above);

        y = enemy.boxMax.y;
        if (section.showDistance)
            y += DrawLabel(ImVec2(center, y), entry.color, entry.outlineColor, DistanceText(entry.distance));
        if (section.showHealth)
            DrawLabel(ImVec2(center, y), entry.color, entry.outlineColor, std::string(I18N::T("ingame_hp")) + ": " + std::to_string(llround(enemy.health)));
    }

    void DrawSkeleton(Enemy::EnemyInfo& info)
    {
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

                const ESP::AgentESPSection& section = from->visible || to->visible ? ESP::enemyESP.visibleSec : ESP::enemyESP.nonVisibleSec;
                ImVec2 fromPos, toPos;
                if (section.showSkeleton && info.distance <= section.skeletonRenderDistance
                    && GetBoneScreenPosition(info, (int)fromBone, fromPos) && GetBoneScreenPosition(info, (int)bones[i], toPos))
                    ImGui::GetBackgroundDrawList()->AddLine(fromPos, toPos, ImGui::GetColorU32(section.skeletonColor), section.skeletonThickness);

                fromBone = bones[i];
                from = to;
            }
        }
    }

    void DrawEnemy(const Entry& entry)
    {
        const EnemyDetails& enemy = entry.enemy;
        if (enemy.section->showBoxes && enemy.hasBox)
            DrawBox(enemy);
        if (enemy.section->showHealthBar && enemy.hasBox)
            DrawHealthBar(enemy);
        if (enemy.section->showInfo)
            DrawEnemyInfo(entry);
        DrawSkeleton(*enemy.info);
    }

    void Draw(const Entries& entries)
    {
        ImGui::PushFont(G::espFont);
        for (const Entry& entry : entries)
        {
            if (entry.kind == Entry::Kind::Enemy)
                DrawEnemy(entry);
            else
                DrawItem(entry);
        }
        ImGui::PopFont();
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

    static Entries entries;
    entries.clear();
    const std::shared_ptr<Enemy::EnemyVec> enemies = Enemy::enemiesReady.load(); // the entries point into it
    if (enemies && ESP::enemyESP.toggleKey.isToggled())
        CollectEnemies(entries, *enemies);
    if (ESP::worldESPToggleKey.isToggled())
        CollectItems(entries);
    Draw(entries);

    if (Aimbot::settings.toggleKey.isToggled())
    {
        RenderAimbotESP();
        Aimbot::RenderHitGhosts();   // Render magic bullet hit ghost effects
        Aimbot::RenderBulletRays();  // Render magic bullet trajectory rays
    }
}

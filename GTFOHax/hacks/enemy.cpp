#include "enemy.h"
#include <array>
#include <cmath>
#include <iostream>
#include <unordered_map>
#include <chrono>
#include <format>
#include <thread>
#include <mutex>
#include <helpers.h>
#include "aimbot.h"
#include "esp.h"
#include "utils/math.h"

namespace Enemy
{
    // Must come before everything that holds an EnemyInfo: unloading the mod destroys these in reverse order,
    // and each EnemyInfo returns itself to the pool
    struct EnemyInfoPool
    {
        std::vector<std::unique_ptr<EnemyInfo>> slots;
        std::vector<EnemyInfo*>                 freeList;
        std::mutex                              mtx;

        std::shared_ptr<EnemyInfo> acquire()
        {
            EnemyInfo* ptr;
            {
                std::lock_guard<std::mutex> lock(mtx);
                if (!freeList.empty())
                {
                    ptr = freeList.back();
                    freeList.pop_back();
                }
                else
                {
                    slots.push_back(std::make_unique<EnemyInfo>());
                    ptr = slots.back().get();
                }
            }
            ptr->reset();
            return std::shared_ptr<EnemyInfo>(ptr, [this](EnemyInfo* p) {
                std::lock_guard<std::mutex> lock(mtx);
                freeList.push_back(p);
            });
        }
    };
    static EnemyInfoPool g_enemyInfoPool;

    std::atomic<std::shared_ptr<EnemyVec>> enemies;
    std::atomic<std::shared_ptr<EnemyVec>> enemiesReady;
    std::atomic<std::shared_ptr<const RenderFrame>> renderFrame;
    static std::array<std::shared_ptr<RenderFrame>, 4> g_renderFrames; // reused
    std::map<std::string, int> enemyIDs;
    std::vector<std::string> enemyNames;

    std::unordered_map<app::EnemyAgent*, EnemyPositionHistory> enemyPositionHistory;

    struct BoneLineCastCache
    {
        app::Vector3 lastBonePos      = {0.0f, 0.0f, 0.0f};
        app::Vector3 lastPlayerEyePos = {0.0f, 0.0f, 0.0f};
        bool         lastVisible      = false;
        bool         valid            = false;
    };

    struct EnemyCacheEntry
    {
        BoneLineCastCache         boneCache[64];
        app::Transform*           boneTransforms[64];
        bool                      boneTransformCached[64];
        app::Dam_EnemyDamageLimb* boneLimb[64];
        bool                      boneLimbResolved[64];
        BoneLineCastCache         fallbackCache;
        std::string               enemyName;
        uint32_t                  lastTouchFrame;

        struct CachedLimb {
            app::Dam_EnemyDamageLimb* ptr       = nullptr;
            app::Transform*           transform  = nullptr;
        };
        CachedLimb cachedLimbs[MAX_DAMAGEABLE_BONES];
        int        cachedLimbCount  = 0;
        bool       cachedLimbsReady = false;

        EnemyCacheEntry()
        {
            memset(boneTransforms, 0, sizeof(boneTransforms));
            memset(boneTransformCached, 0, sizeof(boneTransformCached));
            memset(boneLimb, 0, sizeof(boneLimb));
            memset(boneLimbResolved, 0, sizeof(boneLimbResolved));
            memset(cachedLimbs, 0, sizeof(cachedLimbs));
            lastTouchFrame = 0;
        }
    };

    static std::unordered_map<app::EnemyAgent*, EnemyCacheEntry> linecastCache;

    struct CachedLimbCollider
    {
        app::Dam_EnemyDamageLimb* limbPtr    = nullptr;
        app::GameObject*          gameObject = nullptr;
        app::Collider*            collider   = nullptr;
        int32_t                   instanceId = 0;
        bool                      resolved   = false;
    };

    struct GameVisCache
    {
        BoneLineCastCache  bones[64];
        BoneLineCastCache  fallback;
        BoneLineCastCache  damageableBones[MAX_DAMAGEABLE_BONES];
        CachedLimbCollider limbColliders[MAX_DAMAGEABLE_BONES];
        uint32_t           lastTouchFrame = 0;
    };
    static std::unordered_map<app::EnemyAgent*, GameVisCache> g_gameVisCache;
    static uint32_t g_visFrame = 0;

    static std::thread        g_refreshThread;
    static std::atomic<bool>  g_refreshRunning{false};
    static std::mutex         g_positionHistoryMtx;

    static int      g_maskDefault    = 0;
    static bool     g_maskResolved   = false;
    static uint32_t g_refreshFrame   = 0;

    // Lazy cleanup: only drop a cache entry after we haven't touched it for this many
    // successive refreshes. At the 60 Hz throttle below, 600 ≈ 10 seconds.
    static constexpr uint32_t CACHE_STALE_FRAMES   = 600;
    static constexpr uint32_t CACHE_SWEEP_INTERVAL = 120;


    app::Type* GetColliderType()
    {
        static app::Type* cachedType = nullptr;
        if (!cachedType && app::Collider__TypeInfo && *app::Collider__TypeInfo)
        {
            auto il2cppType = il2cpp_class_get_type(reinterpret_cast<Il2CppClass*>(*app::Collider__TypeInfo));
            if (il2cppType)
                cachedType = reinterpret_cast<app::Type*>(il2cpp_type_get_object(il2cppType));
        }
        return cachedType;
    }

    bool GetLiveLimbColliderInfo(app::Dam_EnemyDamageLimb* limb, app::Collider* cachedCollider,
                                 app::Vector3& outCenter, float& outRadius,
                                 app::Collider*& outCollider, int32_t& outInstanceId,
                                 app::GameObject** ioCachedGameObject,
                                 int32_t cachedInstanceId)
    {
        outCollider = nullptr;
        outInstanceId = 0;
        if (!limb || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(limb), NULL))
            return false;
        if (limb->fields._IsDestroyed_k__BackingField)
            return false;

        app::GameObject* go = (ioCachedGameObject != nullptr) ? *ioCachedGameObject : nullptr;
        if (!go || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(go), NULL))
        {
            go = app::Component_1_get_gameObject(reinterpret_cast<app::Component_1*>(limb), NULL);
            if (!go || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(go), NULL))
                return false;
            if (ioCachedGameObject != nullptr)
                *ioCachedGameObject = go;
        }
        if (!app::GameObject_get_activeInHierarchy(go, NULL))
            return false;

        app::Collider* col = cachedCollider;
        bool reusedCollider = false;
        if (col && app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(col), NULL))
        {
            reusedCollider = true;
        }
        else
        {
            app::Type* colType = GetColliderType();
            if (!colType)
                return false;
            auto comp = app::Component_1_GetComponent(reinterpret_cast<app::Component_1*>(limb), colType, NULL);
            if (!comp || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(comp), NULL))
                return false;
            col = reinterpret_cast<app::Collider*>(comp);
        }

        if (!app::Collider_get_enabled(col, NULL))
            return false;

        app::Bounds bounds{};
        app::Collider_get_bounds_Injected(col, &bounds, NULL);
        float maxExt = (std::max)(bounds.m_Extents.x, (std::max)(bounds.m_Extents.y, bounds.m_Extents.z));
        if (maxExt <= 1e-4f)
            return false; // Empty MeshCollider (e.g. Squidward Normal_HitCollsiion) or degenerate collider

        outCenter = bounds.m_Center;
        outRadius = maxExt;
        outCollider = col;
        outInstanceId = (reusedCollider && cachedInstanceId != 0)
            ? cachedInstanceId
            : app::Object_1_GetInstanceID(reinterpret_cast<app::Object_1*>(col), NULL);
        return true;
    }

    app::Vector3 GetEnemyMovementDirection(app::EnemyAgent* enemy)
    {
        app::Vector3 zeroVec = {0.0f, 0.0f, 0.0f};
        if (enemy == nullptr) return zeroVec;
        std::lock_guard<std::mutex> lock(g_positionHistoryMtx);
        auto it = enemyPositionHistory.find(enemy);
        if (it != enemyPositionHistory.end() && it->second.hasValidDirection)
            return it->second.movementDirection;
        return zeroVec;
    }

    static bool isBoneVisible_cached(BoneLineCastCache& cache, const app::Vector3& bonePos,
                                     const app::Vector3& eyePos)
    {
        if (cache.valid &&
            bonePos.x == cache.lastBonePos.x && bonePos.y == cache.lastBonePos.y && bonePos.z == cache.lastBonePos.z &&
            eyePos.x  == cache.lastPlayerEyePos.x && eyePos.y == cache.lastPlayerEyePos.y && eyePos.z == cache.lastPlayerEyePos.z)
        {
            return cache.lastVisible;
        }

        if (!g_maskResolved)
        {
            g_maskDefault  = (*app::LayerManager__TypeInfo)->static_fields->MASK_DEFAULT;
            g_maskResolved = true;
        }
        cache.lastVisible = !app::Physics_Linecast_1(eyePos, bonePos, g_maskDefault, NULL);
        cache.lastBonePos      = bonePos;
        cache.lastPlayerEyePos = eyePos;
        cache.valid            = true;
        return cache.lastVisible;
    }

    bool isValidDistance(bool visible, float distance)
    {
        if (visible)
        {
            if (ESP::enemyESP.visibleSec.show && (ESP::revealAll || distance < ESP::enemyESP.visibleSec.renderDistance))
                return true;
            if (Aimbot::settings.toggleKey.isToggled() && distance < Aimbot::settings.maxDistance)
                return true;
        }
        else
        {
            if (ESP::enemyESP.nonVisibleSec.show && (ESP::revealAll || distance < ESP::enemyESP.nonVisibleSec.renderDistance))
                return true;
            if (Aimbot::settings.toggleKey.isToggled() && !Aimbot::settings.visibleOnly && distance < Aimbot::settings.maxDistance)
                return true;
        }
        return false;
    }

    void _RefreshEnemyAgents()
    {
        if (G::gameQuit)
            return;
        if (!ESP::enemyESP.toggleKey.isToggled() && !Aimbot::settings.toggleKey.isToggled())
            return;
        if (!G::inLevel || G::localPlayer == nullptr)
            return;

        static bool mapsReserved = false;
        if (!mapsReserved) {
            linecastCache.reserve(512);
            enemyPositionHistory.reserve(512);
            mapsReserved = true;
        }

        ++g_refreshFrame;

        app::Vector3 localPos = G::localPlayer->fields.m_goodPosition;
        static EnemyVec enemiesTemp;
        enemiesTemp.clear();
        if (enemiesTemp.capacity() < 64) enemiesTemp.reserve(128);

        auto courseNodesList = (*app::StaticUpdateManager__TypeInfo)->static_fields->courseNodes;
        for (int i = 0; i < courseNodesList->fields._size; i++)
        {
            auto courseNode = courseNodesList->fields._items->vector[i];
            if (!courseNode) continue;
            auto enemiesList = courseNode->fields.m_enemiesInNode;
            if (!enemiesList) continue;

            for (int j = 0; j < enemiesList->fields._size; j++)
            {
                auto enemyAgent = enemiesList->fields._items->vector[j];
                if (enemyAgent == NULL || !enemyAgent->fields.m_alive)
                    continue;

                app::Vector3 enemyPos = enemyAgent->fields._.m_position;
                float dx = enemyPos.x - localPos.x, dy = enemyPos.y - localPos.y, dz = enemyPos.z - localPos.z;
                float distanceSq = dx*dx + dy*dy + dz*dz;
                float distance = sqrtf(distanceSq);

                float maxDist = (std::max<float>)((std::max<float>)((float)ESP::enemyESP.visibleSec.renderDistance, (float)ESP::enemyESP.nonVisibleSec.renderDistance), (float)Aimbot::settings.maxDistance);
                if (distance > maxDist && !ESP::revealAll)
                {
                    if (distance > maxDist + 50.0f) linecastCache.erase(enemyAgent);
                    continue;
                }

                {
                    std::lock_guard<std::mutex> lock(g_positionHistoryMtx);
                    auto hit = enemyPositionHistory.find(enemyAgent);
                    if (hit != enemyPositionHistory.end())
                    {
                        hit->second.previousPosition = hit->second.currentPosition;
                        hit->second.currentPosition  = enemyPos;
                        float pdx = enemyPos.x - hit->second.previousPosition.x;
                        float pdz = enemyPos.z - hit->second.previousPosition.z;
                        float lenSq = pdx*pdx + pdz*pdz;
                        if (lenSq > 0.0001f)
                        {
                            float len = sqrtf(lenSq);
                            hit->second.movementDirection = { pdx / len, 0.0f, pdz / len };
                            hit->second.hasValidDirection = true;
                        }
                        hit->second.lastTouchFrame = g_refreshFrame;
                    }
                    else
                    {
                        enemyPositionHistory[enemyAgent] = { enemyPos, enemyPos, {0.0f, 0.0f, 0.0f}, false, g_refreshFrame };
                    }
                }

                auto& cacheEntry = linecastCache[enemyAgent];
                cacheEntry.lastTouchFrame = g_refreshFrame;
                if (cacheEntry.enemyName.empty())
                    cacheEntry.enemyName = il2cppi_to_string(
                        app::Object_1_GetName(reinterpret_cast<app::Object_1*>(enemyAgent), NULL));

                struct TempLimb { app::Vector3 pos; app::Dam_EnemyDamageLimb* ptr; };
                TempLimb tempLimbs[MAX_DAMAGEABLE_BONES];
                int tempLimbCount = 0;

                auto enemyInfo = g_enemyInfoPool.acquire();
                enemyInfo->enemyAgent = enemyAgent;
                enemyInfo->enemyDataID = enemyAgent->fields.EnemyDataID;
                enemyInfo->isImmortal = (enemyAgent->fields.Damage != nullptr) ? enemyAgent->fields.Damage->fields.IsImortal : false;
                enemyInfo->enemyObjectName = cacheEntry.enemyName;
                // Only the host's game marks them
                enemyInfo->isScout = enemyAgent->fields._IsScout_k__BackingField || cacheEntry.enemyName.find("Scout") != std::string::npos;
                enemyInfo->distance = distance;
                enemyInfo->bodyCenter = enemyPos;

                auto damageLimbsList = enemyAgent->fields.Damage ? enemyAgent->fields.Damage->fields.DamageLimbs : nullptr;
                if (damageLimbsList) {
                    if (!cacheEntry.cachedLimbsReady) {
                        auto damageLimbs = damageLimbsList->vector;
                        int limbCount = (std::min)((int)damageLimbsList->max_length, MAX_DAMAGEABLE_BONES);
                        for (int k = 0; k < limbCount; k++) {
                            auto limb = damageLimbs[k];
                            if (!limb) continue;
                            auto xform = app::Component_1_get_transform(
                                reinterpret_cast<app::Component_1*>(limb), NULL);
                            if (!xform) continue;
                            auto& cl = cacheEntry.cachedLimbs[cacheEntry.cachedLimbCount++];
                            cl.ptr       = limb;
                            cl.transform = xform;
                        }
                        cacheEntry.cachedLimbsReady = true;
                    }
                    for (int k = 0; k < cacheEntry.cachedLimbCount; k++) {
                        auto& cl = cacheEntry.cachedLimbs[k];
                        app::Vector3 limbPos;
                        app::Transform_get_position_Injected(cl.transform, &limbPos, NULL);
                        tempLimbs[tempLimbCount++] = { limbPos, cl.ptr };
                        Bone& bone = enemyInfo->damageableBones[enemyInfo->damageableBoneCount++];
                        bone = Bone();
                        bone.position      = limbPos;
                        bone.damageable    = true;
                        bone.destroyed     = cl.ptr->fields._IsDestroyed_k__BackingField;
                        bone.active        = !bone.destroyed;
                        bone.limbType      = cl.ptr->fields.m_type;
                        bone.health        = cl.ptr->fields.m_health;
                        bone.weakspotMulti = cl.ptr->fields.m_weakspotDamageMulti;
                        bone.armorMulti    = cl.ptr->fields.m_armorDamageMulti;
                        bone.limbPtr       = cl.ptr;
                    }
                }
                for (auto boneType : Enemy::WantedBones)
                {
                    int idx = static_cast<int>(boneType);
                    if (idx < 0 || idx >= 64) continue;

                    app::Transform* boneTransform;
                    if (cacheEntry.boneTransformCached[idx])
                    {
                        boneTransform = cacheEntry.boneTransforms[idx];
                    }
                    else
                    {
                        boneTransform = app::Animator_GetBoneTransform(enemyAgent->fields.Anim, boneType, NULL);
                        cacheEntry.boneTransforms[idx] = boneTransform;
                        cacheEntry.boneTransformCached[idx] = true;
                    }
                    if (boneTransform == nullptr) continue;

                    Bone bone;
                    app::Transform_get_position_Injected(boneTransform, &bone.position, NULL);
                    bone.transform = boneTransform;

                    app::Dam_EnemyDamageLimb* matchedLimb = cacheEntry.boneLimb[idx];
                    if (matchedLimb == nullptr && !cacheEntry.boneLimbResolved[idx])
                    {
                        for (int k = 0; k < tempLimbCount; k++) {
                            if (tempLimbs[k].pos.x == bone.position.x &&
                                tempLimbs[k].pos.y == bone.position.y &&
                                tempLimbs[k].pos.z == bone.position.z) {
                                matchedLimb = tempLimbs[k].ptr;
                                cacheEntry.boneLimb[idx] = matchedLimb;
                                break;
                            }
                        }
                        cacheEntry.boneLimbResolved[idx] = true;
                    }
                    if (matchedLimb)
                    {
                        bone.damageable = true;
                        bone.destroyed  = matchedLimb->fields._IsDestroyed_k__BackingField;
                        bone.limbType   = matchedLimb->fields.m_type;
                        bone.health     = matchedLimb->fields.m_health;
                        bone.limbPtr    = matchedLimb;
                    }

                    enemyInfo->bones[idx] = std::move(bone);
                    enemyInfo->hasBone[idx] = true;
                }

                bool hasEssentialBones = enemyInfo->hasBone[static_cast<int>(app::HumanBodyBones__Enum::Head)] &&
                                         enemyInfo->hasBone[static_cast<int>(app::HumanBodyBones__Enum::LeftFoot)] &&
                                         enemyInfo->hasBone[static_cast<int>(app::HumanBodyBones__Enum::RightFoot)];

                if (!hasEssentialBones)
                {
                    enemyInfo->fallbackBone.position = enemyPos;
                    enemyInfo->useFallback = true;
                }

                // Include enemy if it would be valid under *any* visibility state.
                // Actual visible flag is set by UpdateEnemyVisibility() on the game thread.
                if (isValidDistance(true, distance) || isValidDistance(false, distance))
                    enemiesTemp.push_back(std::move(enemyInfo));
            }
        }

        if ((g_refreshFrame % CACHE_SWEEP_INTERVAL) == 0)
        {
            for (auto it = linecastCache.begin(); it != linecastCache.end(); )
            {
                if (it->second.lastTouchFrame + CACHE_STALE_FRAMES < g_refreshFrame)
                    it = linecastCache.erase(it);
                else
                    ++it;
            }
            {
                std::lock_guard<std::mutex> lock(g_positionHistoryMtx);
                for (auto it = enemyPositionHistory.begin(); it != enemyPositionHistory.end(); )
                {
                    if (it->second.lastTouchFrame + CACHE_STALE_FRAMES < g_refreshFrame)
                        it = enemyPositionHistory.erase(it);
                    else
                        ++it;
                }
            }
        }

        enemies.store(std::make_shared<EnemyVec>(std::move(enemiesTemp)));
    }

    void _SpawnEnemy(int id, app::AgentMode__Enum agentMode)
    {
        app::EnemyAllocator* enemyAllocator = (*app::EnemyAllocator__TypeInfo)->static_fields->Current;
        app::PlayerAgent* localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        if (!localPlayer) return;
        app::Agent* localPlayerAgent = reinterpret_cast<app::Agent*>(localPlayer);
        app::Quaternion playerRotation = app::Agent_get_Rotation(localPlayerAgent, NULL);
        app::AIG_CourseNode* courseNode = localPlayer->fields.m_courseNode;

        app::Vector3 screenCenter = { G::screenWidth / 2.0f, G::screenHeight / 2.0f, 0 };
        app::Ray screenCenterRay = app::Camera_ScreenPointToRay_2(G::mainCamera, screenCenter, NULL);
        app::RaycastHit raycastHit;
        if (app::Physics_Raycast_14(screenCenterRay, &raycastHit, 200, NULL))
        {
            app::EnemyAllocator_ResetAllowedToSpawn(NULL);
            app::EnemyAllocator_SpawnEnemy(enemyAllocator, id, courseNode, agentMode, raycastHit.m_Point, playerRotation, nullptr, 0, nullptr);
        }
    }

    void UpdateEnemyVisibility()
    {
        const bool espActive = ESP::enemyESP.toggleKey.isToggled() &&
            (ESP::enemyESP.visibleSec.show || ESP::enemyESP.nonVisibleSec.show);
        const bool aimbotActive = Aimbot::settings.toggleKey.isToggled();
        if (!espActive && !aimbotActive)
            return;
        if (G::localPlayer == nullptr)
            return;

        static bool reservedOnce = false;
        if (!reservedOnce)
        {
            g_gameVisCache.reserve(512);
            reservedOnce = true;
        }

        ++g_visFrame;
        app::Vector3 eyePos = G::localPlayer->fields.m_eyePosition;

        app::Vector3 playerForwardVec = { 0.0f, 0.0f, 1.0f };
        bool hasForwardVec = false;
        if (aimbotActive)
        {
            auto localPA = reinterpret_cast<app::LocalPlayerAgent*>(G::localPlayer);
            if (localPA && localPA->fields.m_FPSCamera)
            {
                playerForwardVec = app::FPSCamera_get_Forward(localPA->fields.m_FPSCamera, NULL);
                hasForwardVec = true;
            }
        }
        const float aimHalfFov = Aimbot::settings.aimFov * 0.5f;
        const bool aimVisibleOnly = Aimbot::settings.visibleOnly;

        auto snapshot = enemies.load();
        if (!snapshot) return;

        for (auto& enemyInfo : *snapshot)
        {
            if (!enemyInfo) continue;
            app::EnemyAgent* agent = enemyInfo->enemyAgent;
            if (!agent || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(agent), NULL) || !agent->fields.m_alive)
            {
                enemyInfo->visible = false;
                enemyInfo->isImmortal = true;
                enemyInfo->aimbotLimbsValid = false;
                enemyInfo->damageableBoneCount = 0;
                continue;
            }

            enemyInfo->location = Rooms::GetLocation(agent->fields.m_courseNode);

            // Refresh live immortality flag on main thread (catches screaming Scouts immediately)
            enemyInfo->isImmortal = (agent->fields.Damage != nullptr) ? agent->fields.Damage->fields.IsImortal : false;

            auto& visCache = g_gameVisCache[agent];
            visCache.lastTouchFrame = g_visFrame;

            bool anyVisible = false;

            if (espActive)
            {
                if (enemyInfo->useFallback)
                {
                    isBoneVisible_cached(visCache.fallback, enemyInfo->fallbackBone.position, eyePos);
                    enemyInfo->fallbackBone.visible = visCache.fallback.lastVisible;
                    anyVisible = visCache.fallback.lastVisible;
                }
                else
                {
                    for (auto boneType : Enemy::WantedBones)
                    {
                        int idx = static_cast<int>(boneType);
                        if (idx < 0 || idx >= 64 || !enemyInfo->hasBone[idx]) continue;
                        isBoneVisible_cached(visCache.bones[idx], enemyInfo->bones[idx].position, eyePos);
                        enemyInfo->bones[idx].visible = visCache.bones[idx].lastVisible;
                        if (visCache.bones[idx].lastVisible) anyVisible = true;
                    }
                }
            }

            // Skip per-limb collider validation & linecasts when Aimbot is off or this enemy
            // cannot be targeted (immortal, beyond maxDistance, or well outside aim FOV).
            bool needAimbotLimbs = aimbotActive
                && enemyInfo->damageableBoneCount > 0
                && enemyInfo->enemyDataID != ENEMY_ID_TANK_BOSS
                && !enemyInfo->isImmortal
                && enemyInfo->distance <= Aimbot::settings.maxDistance;

            if (needAimbotLimbs && hasForwardVec && enemyInfo->distance > 8.0f && aimHalfFov < 170.0f)
            {
                // Generous angular margin (4.5m max enemy radius + 5 deg) so even giant bosses
                // like Kraken/Tank/Mother are never culled while any limb is inside aimFov.
                float ratio = (std::min)(1.0f, 4.5f / enemyInfo->distance);
                float coarseHalfFov = aimHalfFov + asinf(ratio) * 57.29577951308232f + 5.0f;
                if (coarseHalfFov < 179.0f)
                {
                    app::Vector3 bodyDelta = Math::Vector3Sub(enemyInfo->bodyCenter, eyePos);
                    if (Math::Vector3AngleDeg(playerForwardVec, bodyDelta) > coarseHalfFov)
                        needAimbotLimbs = false;
                }
            }

            enemyInfo->aimbotLimbsValid = needAimbotLimbs;

            if (needAimbotLimbs)
            {
                // Main-thread validation & hitbox-center lookup for every damageable limb
                app::Vector3 armorSum = { 0.0f, 0.0f, 0.0f };
                int armorCount = 0;
                app::Vector3 normalSum = { 0.0f, 0.0f, 0.0f };
                int normalCount = 0;

                for (int k = 0; k < enemyInfo->damageableBoneCount; k++)
                {
                    Bone& b = enemyInfo->damageableBones[k];
                    auto& lc = visCache.limbColliders[k];

                    if (!b.limbPtr)
                    {
                        b.active = false;
                        b.visible = false;
                        continue;
                    }

                    if (lc.limbPtr != b.limbPtr)
                    {
                        lc.limbPtr = b.limbPtr;
                        lc.gameObject = nullptr;
                        lc.collider = nullptr;
                        lc.instanceId = 0;
                        lc.resolved = false;
                    }

                    app::Collider* cachedCol = lc.resolved ? lc.collider : nullptr;
                    int32_t cachedId = lc.resolved ? lc.instanceId : 0;
                    app::Vector3 center = b.position;
                    float radius = 0.25f;
                    app::Collider* liveCol = nullptr;
                    int32_t colId = 0;

                    if (GetLiveLimbColliderInfo(b.limbPtr, cachedCol, center, radius, liveCol, colId, &lc.gameObject, cachedId))
                    {
                        lc.collider = liveCol;
                        lc.instanceId = colId;
                        lc.resolved = true;

                        // Refresh live damage fields (e.g. Big Flyer mouth switching Weakspot <-> Armor dynamically)
                        b.destroyed     = false;
                        b.limbType      = b.limbPtr->fields.m_type;
                        b.health        = b.limbPtr->fields.m_health;
                        b.weakspotMulti = b.limbPtr->fields.m_weakspotDamageMulti;
                        b.armorMulti    = b.limbPtr->fields.m_armorDamageMulti;

                        b.active = true;
                        b.position = center;
                        b.boundsRadius = radius;
                        b.colliderPtr = liveCol;
                        b.colliderInstanceId = colId;

                        if (b.limbType == app::eLimbDamageType__Enum::Armor)
                        {
                            armorSum.x += center.x; armorSum.y += center.y; armorSum.z += center.z;
                            armorCount++;
                        }
                        else if (b.limbType == app::eLimbDamageType__Enum::Normal)
                        {
                            normalSum.x += center.x; normalSum.y += center.y; normalSum.z += center.z;
                            normalCount++;
                        }

                        if (aimVisibleOnly)
                        {
                            isBoneVisible_cached(visCache.damageableBones[k], b.position, eyePos);
                            b.visible = visCache.damageableBones[k].lastVisible;
                        }
                        else
                        {
                            b.visible = true;
                        }
                    }
                    else
                    {
                        b.active = false;
                        b.visible = false;
                        b.colliderPtr = nullptr;
                        b.colliderInstanceId = 0;
                    }
                }

                // Compute a reliable body center for outward-normal tumor targeting
                if (!enemyInfo->useFallback)
                {
                    const Bone* chest = enemyInfo->getBone(app::HumanBodyBones__Enum::Chest);
                    const Bone* spine = enemyInfo->getBone(app::HumanBodyBones__Enum::Spine);
                    const Bone* hips  = enemyInfo->getBone(app::HumanBodyBones__Enum::Hips);
                    if (chest)      enemyInfo->bodyCenter = chest->position;
                    else if (spine) enemyInfo->bodyCenter = spine->position;
                    else if (hips)  enemyInfo->bodyCenter = hips->position;
                }
                else if (armorCount > 0)
                {
                    float inv = 1.0f / static_cast<float>(armorCount);
                    enemyInfo->bodyCenter = { armorSum.x * inv, armorSum.y * inv, armorSum.z * inv };
                }
                else if (normalCount > 0)
                {
                    float inv = 1.0f / static_cast<float>(normalCount);
                    enemyInfo->bodyCenter = { normalSum.x * inv, normalSum.y * inv, normalSum.z * inv };
                }
            }

            enemyInfo->visible = anyVisible;
        }

        if ((g_visFrame % CACHE_SWEEP_INTERVAL) == 0)
        {
            for (auto it = g_gameVisCache.begin(); it != g_gameVisCache.end(); )
            {
                if (it->second.lastTouchFrame + CACHE_STALE_FRAMES < g_visFrame)
                    it = g_gameVisCache.erase(it);
                else
                    ++it;
            }
        }

        enemiesReady.store(snapshot);
    }

    // Like op_Implicit, but cheap enough for every bone
    static bool IsUnityObjectAlive(const void* object)
    {
        return object && reinterpret_cast<const app::Object_1*>(object)->fields.m_CachedPtr;
    }

    // Generous, because only the position of its feet is known
    static bool CanBeOnScreen(const app::Vector3& pos, const app::Matrix4x4& m)
    {
        constexpr float SIZE = 8.0f;
        const float depth = m.m30 * pos.x + m.m31 * pos.y + m.m32 * pos.z + m.m33;
        const float x = m.m00 * pos.x + m.m01 * pos.y + m.m02 * pos.z + m.m03;
        const float zoom = std::sqrt(m.m00 * m.m00 + m.m01 * m.m01 + m.m02 * m.m02);
        return depth > -SIZE && std::abs(x) < (std::max)(depth, 0.0f) + SIZE * (zoom + 1.0f);
    }

    void CaptureRenderFrame(const app::Matrix4x4& viewMatrix)
    {
        std::shared_ptr<RenderFrame> frame;
        for (auto& candidate : g_renderFrames)
        {
            if (!candidate)
                candidate = std::make_shared<RenderFrame>();
            // Nobody else can get one that isn't in renderFrame
            if (candidate.use_count() == 1)
            {
                std::atomic_thread_fence(std::memory_order_acquire);
                frame = candidate;
                break;
            }
        }
        if (!frame)
            frame = std::make_shared<RenderFrame>();

        frame->viewMatrix = viewMatrix;
        frame->enemies = ESP::enemyESP.toggleKey.isToggled() ? enemiesReady.load() : nullptr;
        frame->poses.resize(frame->enemies ? frame->enemies->size() : 0);
        for (size_t i = 0; i < frame->poses.size(); i++)
        {
            const EnemyInfo& info = *(*frame->enemies)[i];
            RenderFrame::Pose& pose = frame->poses[i];
            const bool isAlive = IsUnityObjectAlive(info.enemyAgent) && info.enemyAgent->fields.m_alive;
            const bool isRead = isAlive && CanBeOnScreen(info.enemyAgent->fields._.m_position, viewMatrix);
            pose.fallback = isAlive ? info.enemyAgent->fields._.m_position : info.fallbackBone.position;
            for (const auto boneType : WantedBones)
            {
                const int bone = static_cast<int>(boneType);
                if (!info.hasBone[bone])
                    continue;
                if (isRead && IsUnityObjectAlive(info.bones[bone].transform))
                    app::Transform_get_position_Injected(info.bones[bone].transform, &pose.bones[bone], NULL);
                else
                    pose.bones[bone] = info.bones[bone].position;
            }
        }
        renderFrame.store(std::move(frame));
    }

    void RefreshEnemyAgents()
    {
        static std::once_flag s_startOnce;
        std::call_once(s_startOnce, []() {
            g_refreshRunning.store(true, std::memory_order_relaxed);
            g_refreshThread = std::thread([]() {
                while (g_refreshRunning.load(std::memory_order_relaxed))
                {
                    {
                        std::shared_lock<std::shared_mutex> levelLock(G::levelMtx);
                        _RefreshEnemyAgents();
                    }
                    std::this_thread::sleep_for(std::chrono::milliseconds(4));
                }
            });
        });
    }

    void StopRefreshThread()
    {
        g_refreshRunning.store(false, std::memory_order_relaxed);
        if (g_refreshThread.joinable())
            g_refreshThread.join();
    }

    // Call with G::levelMtx held exclusively. All of this is rebuilt by the next refresh.
    void ClearLevelCaches()
    {
        enemies.store(nullptr);
        enemiesReady.store(nullptr);
        renderFrame.store(nullptr);
        for (auto& frame : g_renderFrames)
            frame.reset();
        linecastCache.clear();
        g_gameVisCache.clear();
    }

    void SpawnEnemy(int id, app::AgentMode__Enum agentMode)
    {
        G::callbacks.push([id, agentMode] { _SpawnEnemy(id, agentMode); });
    }
}

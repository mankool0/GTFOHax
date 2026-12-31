#include "aimbot.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include "enemy.h"
#include "player.h"
#include "utils/math.h"

namespace Aimbot
{
    Settings settings;
    app::Vector3 silentAimBone;
    bool isSilentAiming = false;
    app::EnemyAgent* targetEnemy = nullptr;
    app::Dam_EnemyDamageLimb* targetLimb = nullptr;
    static app::Collider* targetCollider = nullptr;
    static int32_t targetColliderId = 0;
    static app::Vector3 targetBodyCenter = { 0.0f, 0.0f, 0.0f };
    static float targetBoundsRadius = 0.25f;
    static bool targetUseOutwardOffset = false;

    // Latest expected impact point & limb type for ESP X-marker rendering (all aimbot modes)
    static bool hasExpectedHitPoint = false;
    static app::Vector3 expectedHitPoint = { 0.0f, 0.0f, 0.0f };
    static app::eLimbDamageType__Enum expectedHitLimbType = app::eLimbDamageType__Enum::Normal;

    static inline bool IsArmorAllowed()
    {
        return settings.aimAtArmor || Player::forceWeakspotToggleKey.isToggled();
    }

    static inline int GetLimbTier(app::eLimbDamageType__Enum type)
    {
        switch (type)
        {
            case app::eLimbDamageType__Enum::Weakspot: return 3;
            case app::eLimbDamageType__Enum::Normal:   return 2;
            case app::eLimbDamageType__Enum::Armor:    return 1;
            default:                                   return 0;
        }
    }

    static inline bool IsLimbDamageableCandidate(const Enemy::Bone& bone, bool allowArmor)
    {
        if (!bone.active || bone.destroyed || !bone.limbPtr)
            return false;
        if (!allowArmor && bone.limbType == app::eLimbDamageType__Enum::Armor)
            return false;
        return true;
    }

    static inline bool IsEnemySkipped(const Enemy::EnemyInfo* enemyInfo)
    {
        if (!enemyInfo || !enemyInfo->enemyAgent)
            return true;
        if (enemyInfo->enemyDataID == Enemy::ENEMY_ID_TANK_BOSS)
            return true; // Always skip The Immortal (Tank_Boss, ID=47)
        if (enemyInfo->isImmortal)
            return true; // Screaming Scout (Dam_EnemyDamageBase.IsImortal == true)
        if (settings.maxDistance < enemyInfo->distance)
            return true;

        auto agent = enemyInfo->enemyAgent;
        if (!app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(agent), NULL) || !agent->fields.m_alive)
            return true;

        auto dmgBase = agent->fields.Damage;
        if (!dmgBase || dmgBase->fields.IsImortal)
            return true;

        auto syncedDmg = reinterpret_cast<app::Dam_SyncedDamageBase*>(dmgBase);
        if (syncedDmg->fields._Health_k__BackingField <= 0.0f)
            return true;

        if (!enemyInfo->aimbotLimbsValid || enemyInfo->damageableBoneCount <= 0)
            return true;

        return false;
    }

    static inline int32_t GetBulletRayMask(bool checkWalls)
    {
        auto staticFields = (*app::LayerManager__TypeInfo)->static_fields;
        return checkWalls ? staticFields->MASK_BULLETWEAPON_RAY : staticFields->MASK_ENEMY_DAMAGABLE;
    }

    // With Visible Only off, targets are picked through walls. A normal bullet still stops at the wall,
    // so there is no hit point to show then.
    static bool CanBulletReachPoint(const app::Vector3& eyePos, const app::Vector3& point, int32_t targetColliderInstanceId)
    {
        if (settings.magicBullet || settings.visibleOnly)
            return true;

        app::Vector3 delta = Math::Vector3Sub(point, eyePos);
        float dist = sqrtf(delta.x * delta.x + delta.y * delta.y + delta.z * delta.z);
        float checkDist = dist - 0.05f; // stop short of the surface that is meant to be hit
        if (checkDist <= 0.0f)
            return true;

        app::Vector3 dir = { delta.x / dist, delta.y / dist, delta.z / dist };
        app::RaycastHit hit{};
        if (!app::Physics_Raycast_5(eyePos, dir, &hit, checkDist, GetBulletRayMask(true), NULL))
            return true;
        // At point-blank range the point is inside the target's own collider
        return targetColliderInstanceId != 0 && hit.m_Collider == targetColliderInstanceId;
    }

    static bool CheckBulletCanHitLimb(const app::Vector3& eyePos,
                                      const Enemy::EnemyInfo* enemyInfo,
                                      const Enemy::Bone& bone,
                                      bool allowArmor,
                                      int32_t rayMask,
                                      app::Vector3& outAimPos,
                                      bool& outUsedOutwardOffset,
                                      app::Vector3* outHitPos = nullptr,
                                      app::eLimbDamageType__Enum* outHitLimbType = nullptr)
    {
        auto tryPoint = [&](const app::Vector3& pt) -> bool {
            app::Vector3 delta = Math::Vector3Sub(pt, eyePos);
            float distSq = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
            if (distSq <= 1e-6f)
            {
                if (outHitPos) *outHitPos = pt;
                if (outHitLimbType) *outHitLimbType = bone.limbType;
                return true;
            }
            float dist = sqrtf(distSq);
            if (dist <= bone.boundsRadius + 0.08f)
            {
                if (outHitPos) *outHitPos = pt;
                if (outHitLimbType) *outHitLimbType = bone.limbType;
                return true; // Point-blank inside/touching target collider
            }

            app::Vector3 dir = { delta.x / dist, delta.y / dist, delta.z / dist };
            app::RaycastHit hit{};
            if (!app::Physics_Raycast_5(eyePos, dir, &hit, dist + bone.boundsRadius + 0.5f, rayMask, NULL))
                return false;

            if (bone.colliderInstanceId != 0 && hit.m_Collider == bone.colliderInstanceId)
            {
                if (outHitPos) *outHitPos = hit.m_Point;
                if (outHitLimbType) *outHitLimbType = bone.limbType;
                return true;
            }

            // Accept if first-hit is another active, equally-good or better allowed limb on the
            // same enemy (e.g. an overlapping tumor right in front); reject walls and Armor blockers.
            if (hit.m_Collider != 0)
            {
                int targetTier = GetLimbTier(bone.limbType);
                for (int i = 0; i < enemyInfo->damageableBoneCount; i++)
                {
                    const Enemy::Bone& other = enemyInfo->damageableBones[i];
                    if (other.active && other.colliderInstanceId == hit.m_Collider)
                    {
                        if (!allowArmor && other.limbType == app::eLimbDamageType__Enum::Armor)
                            return false;
                        if (GetLimbTier(other.limbType) >= targetTier)
                        {
                            if (outHitPos) *outHitPos = hit.m_Point;
                            if (outHitLimbType) *outHitLimbType = other.limbType;
                            return true;
                        }
                        return false;
                    }
                }
            }
            return false;
        };

        if (tryPoint(bone.position))
        {
            outAimPos = bone.position;
            outUsedOutwardOffset = false;
            return true;
        }

        // For partially embedded tumors viewed obliquely (Tank/Mother/Kraken/FlyerBig),
        // test a point shifted 45% toward the outer surface of the collider.
        app::Vector3 outward = Math::Vector3Sub(bone.position, enemyInfo->bodyCenter);
        float outLenSq = outward.x * outward.x + outward.y * outward.y + outward.z * outward.z;
        if (outLenSq > 1e-4f && bone.boundsRadius > 0.02f)
        {
            float invLen = 1.0f / sqrtf(outLenSq);
            float shift = bone.boundsRadius * 0.45f;
            app::Vector3 surfacePt = {
                bone.position.x + outward.x * invLen * shift,
                bone.position.y + outward.y * invLen * shift,
                bone.position.z + outward.z * invLen * shift
            };
            if (tryPoint(surfacePt))
            {
                outAimPos = surfacePt;
                outUsedOutwardOffset = true;
                return true;
            }
        }
        return false;
    }

    static void ClearLockedTarget()
    {
        std::lock_guard<std::mutex> lock(G::enemyAimMtx);
        isSilentAiming = false;
        targetEnemy = nullptr;
        targetLimb = nullptr;
        targetCollider = nullptr;
        targetColliderId = 0;
        targetUseOutwardOffset = false;
        hasExpectedHitPoint = false;
    }

    bool GetExpectedHitPoint(app::Vector3& outPos, app::eLimbDamageType__Enum& outLimbType)
    {
        std::lock_guard<std::mutex> lock(G::enemyAimMtx);
        if (!hasExpectedHitPoint)
            return false;
        outPos = expectedHitPoint;
        outLimbType = expectedHitLimbType;
        return true;
    }
    
    // Hit ghost storage
    std::vector<HitGhost> hitGhosts;
    std::mutex hitGhostMtx;
    
    // Bullet ray storage
    std::vector<BulletRay> bulletRays;
    std::mutex bulletRayMtx;
    
    void AddHitGhost(const std::map<app::HumanBodyBones__Enum, Enemy::Bone>& bones)
    {
        if (!settings.hitGhostEnabled || bones.empty())
            return;
            
        std::lock_guard<std::mutex> lock(hitGhostMtx);
        hitGhosts.emplace_back(bones, settings.hitGhostDuration);
        
        // Limit max number of ghosts to prevent memory issues
        if (hitGhosts.size() > 50)
        {
            hitGhosts.erase(hitGhosts.begin());
        }
    }
    
    void CleanupHitGhosts()
    {
        std::lock_guard<std::mutex> lock(hitGhostMtx);
        hitGhosts.erase(
            std::remove_if(hitGhosts.begin(), hitGhosts.end(), 
                [](const HitGhost& ghost) { return ghost.IsExpired(); }),
            hitGhosts.end()
        );
    }
    
    void RenderHitGhosts()
    {
        if (!settings.hitGhostEnabled || !settings.magicBullet)
            return;
            
        CleanupHitGhosts();
        
        std::lock_guard<std::mutex> lock(hitGhostMtx);
        
        for (const HitGhost& ghost : hitGhosts)
        {
            float alpha = ghost.GetAlpha();
            if (alpha <= 0.0f)
                continue;
                
            // Create color with fading alpha
            ImVec4 color = settings.hitGhostColor;
            color.w *= alpha;
            ImU32 colorU32 = ImGui::GetColorU32(color);
            
            // Draw skeleton bones for each group
            for (const auto& boneGroup : Enemy::skeletonBones)
            {
                app::Vector3 prevPos = {0, 0, 0};
                bool hasPrev = false;
                
                for (const auto& boneType : boneGroup)
                {
                    int idx = static_cast<int>(boneType);
                    if (idx < 0 || idx >= 64 || !ghost.hasBone[idx])
                        continue;
                        
                    app::Vector3 curPos = ghost.skeletonPositions[idx];
                    
                    if (hasPrev && !(prevPos.x == 0.0f && prevPos.y == 0.0f && prevPos.z == 0.0f))
                    {
                        // Draw bone line
                        ImVec2 screenStart, screenEnd;
                        if (Math::WorldToScreen(prevPos, screenStart) && 
                            Math::WorldToScreen(curPos, screenEnd))
                        {
                            ImGui::GetBackgroundDrawList()->AddLine(
                                screenStart, screenEnd, colorU32, settings.hitGhostThickness);
                        }
                    }
                    
                    prevPos = curPos;
                    hasPrev = true;
                }
            }
        }
    }
    
    void AddBulletRay(app::Vector3 startPos, app::Vector3 endPos)
    {
        if (!settings.bulletRayEnabled)
            return;
            
        std::lock_guard<std::mutex> lock(bulletRayMtx);
        bulletRays.emplace_back(startPos, endPos, settings.bulletRayDuration);
        
        // Limit max number of rays to prevent visual clutter
        if (bulletRays.size() > 50)
        {
            bulletRays.erase(bulletRays.begin());
        }
    }
    
    void CleanupBulletRays()
    {
        std::lock_guard<std::mutex> lock(bulletRayMtx);
        bulletRays.erase(
            std::remove_if(bulletRays.begin(), bulletRays.end(),
                [](const BulletRay& ray) { return ray.IsExpired(); }),
            bulletRays.end()
        );
    }
    
    void RenderBulletRays()
    {
        if (!settings.bulletRayEnabled || !settings.magicBullet)
            return;
            
        CleanupBulletRays();
        
        std::lock_guard<std::mutex> lock(bulletRayMtx);
        
        for (const BulletRay& ray : bulletRays)
        {
            float alpha = ray.GetAlpha();
            if (alpha <= 0.0f)
                continue;
                
            // Create color with fading alpha
            ImVec4 color = settings.bulletRayColor;
            color.w *= alpha;
            ImU32 colorU32 = ImGui::GetColorU32(color);
            
            // Convert world positions to screen positions and draw line
            // Need to copy to non-const variables for WorldToScreen
            app::Vector3 startPos = ray.startPos;
            app::Vector3 endPos = ray.endPos;
            ImVec2 screenStart, screenEnd;
            if (Math::WorldToScreen(startPos, screenStart) && 
                Math::WorldToScreen(endPos, screenEnd))
            {
                ImGui::GetBackgroundDrawList()->AddLine(
                    screenStart, screenEnd, colorU32, settings.bulletRayThickness);
            }
        }
    }

    ActiveTargetSnapshot GetCurrentTargetSnapshot()
    {
        ActiveTargetSnapshot snap;
        std::lock_guard<std::mutex> lock(G::enemyAimMtx);

        if (targetEnemy == nullptr)
            return snap;

        const Enemy::EnemyInfo* matchedInfo = nullptr;
        auto aimSnap = Enemy::enemiesReady.load();
        if (aimSnap)
        {
            for (const auto& enemyInfo : *aimSnap)
            {
                if (enemyInfo && enemyInfo->enemyAgent == targetEnemy)
                {
                    matchedInfo = enemyInfo.get();
                    break;
                }
            }
        }

        if (!matchedInfo)
        {
            targetEnemy = nullptr;
            targetLimb = nullptr;
            targetCollider = nullptr;
            targetColliderId = 0;
            targetUseOutwardOffset = false;
            return snap;
        }

        if (matchedInfo->enemyDataID == Enemy::ENEMY_ID_TANK_BOSS)
            return snap;

        if (!app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(targetEnemy), NULL) || !targetEnemy->fields.m_alive)
            return snap;

        auto dmgBase = targetEnemy->fields.Damage;
        if (!dmgBase || dmgBase->fields.IsImortal)
            return snap;

        auto syncedDmg = reinterpret_cast<app::Dam_SyncedDamageBase*>(dmgBase);
        if (syncedDmg->fields._Health_k__BackingField <= 0.0f)
            return snap;

        bool allowArmor = IsArmorAllowed();

        auto fillFromLimb = [&](app::Dam_EnemyDamageLimb* limb, app::Collider* cachedCol, bool useOutward) -> bool {
            if (!limb || !app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(limb), NULL))
                return false;
            if (!allowArmor && limb->fields.m_type == app::eLimbDamageType__Enum::Armor)
                return false;

            app::Vector3 center{};
            float radius = 0.25f;
            app::Collider* liveCol = nullptr;
            int32_t colId = 0;
            if (!Enemy::GetLiveLimbColliderInfo(limb, cachedCol, center, radius, liveCol, colId))
                return false;

            app::Vector3 aimPt = center;
            if (useOutward && !settings.magicBullet)
            {
                app::Vector3 outward = Math::Vector3Sub(center, matchedInfo->bodyCenter);
                float outLenSq = outward.x * outward.x + outward.y * outward.y + outward.z * outward.z;
                if (outLenSq > 1e-4f && radius > 0.02f)
                {
                    float invLen = 1.0f / sqrtf(outLenSq);
                    float shift = radius * 0.45f;
                    aimPt = {
                        center.x + outward.x * invLen * shift,
                        center.y + outward.y * invLen * shift,
                        center.z + outward.z * invLen * shift
                    };
                }
            }

            snap.valid = true;
            snap.enemy = targetEnemy;
            snap.limb = limb;
            snap.collider = liveCol;
            snap.colliderInstanceId = colId;
            snap.colliderCenter = center;
            snap.aimPos = aimPt;
            snap.bodyCenter = matchedInfo->bodyCenter;
            snap.boundsRadius = radius;
            return true;
        };

        if (targetLimb != nullptr && fillFromLimb(targetLimb, targetCollider, targetUseOutwardOffset))
            return snap;

        // If the locked limb just popped/disabled mid-frame (e.g. multi-pellet shotgun burst),
        // try switching immediately to another live valid limb on the same enemy.
        app::Vector3 eyePos = G::localPlayer ? G::localPlayer->fields.m_eyePosition : app::Vector3(0.0f, 0.0f, 0.0f);
        int32_t rayMask = GetBulletRayMask(settings.visibleOnly);
        int bestIdx = -1;
        int bestTier = -1;
        float bestHealth = -1.0f;
        app::Vector3 bestAimPos{};
        bool bestUsedOutward = false;

        for (int bi = 0; bi < matchedInfo->damageableBoneCount; bi++)
        {
            const Enemy::Bone& b = matchedInfo->damageableBones[bi];
            if (!b.limbPtr || b.limbPtr == targetLimb)
                continue;
            if (!app::Object_1_op_Implicit(reinterpret_cast<app::Object_1*>(b.limbPtr), NULL))
                continue;
            auto liveType = b.limbPtr->fields.m_type;
            if (!allowArmor && liveType == app::eLimbDamageType__Enum::Armor)
                continue;

            app::Vector3 center{};
            float radius = 0.25f;
            app::Collider* liveCol = nullptr;
            int32_t colId = 0;
            if (!Enemy::GetLiveLimbColliderInfo(b.limbPtr, b.colliderPtr, center, radius, liveCol, colId))
                continue;

            Enemy::Bone liveBone = b;
            liveBone.active = true;
            liveBone.destroyed = false;
            liveBone.limbType = liveType;
            liveBone.health = b.limbPtr->fields.m_health;
            liveBone.position = center;
            liveBone.boundsRadius = radius;
            liveBone.colliderPtr = liveCol;
            liveBone.colliderInstanceId = colId;

            app::Vector3 candAim = center;
            bool candOutward = false;
            if (!settings.magicBullet && G::localPlayer != nullptr)
            {
                if (!CheckBulletCanHitLimb(eyePos, matchedInfo, liveBone, allowArmor, rayMask, candAim, candOutward))
                    continue;
            }
            else if (settings.visibleOnly && !b.visible)
            {
                continue;
            }

            int tier = GetLimbTier(liveType);
            if (bestIdx == -1 || tier > bestTier || (tier == bestTier && liveBone.health > bestHealth))
            {
                bestIdx = bi;
                bestTier = tier;
                bestHealth = liveBone.health;
                bestAimPos = candAim;
                bestUsedOutward = candOutward;
            }
        }

        if (bestIdx != -1)
        {
            const Enemy::Bone& chosen = matchedInfo->damageableBones[bestIdx];
            if (fillFromLimb(chosen.limbPtr, chosen.colliderPtr, bestUsedOutward))
            {
                snap.aimPos = bestAimPos;
                targetLimb = snap.limb;
                targetCollider = snap.collider;
                targetColliderId = snap.colliderInstanceId;
                targetBoundsRadius = snap.boundsRadius;
                targetUseOutwardOffset = bestUsedOutward;
                silentAimBone = snap.aimPos;
                expectedHitPoint = snap.aimPos;
                expectedHitLimbType = chosen.limbPtr->fields.m_type;
                hasExpectedHitPoint = CanBulletReachPoint(eyePos, snap.aimPos, snap.colliderInstanceId);
                return snap;
            }
        }

        return snap;
    }

    // Get the real-time position of the target bone
    app::Vector3 GetCurrentTargetPosition()
    {
        ActiveTargetSnapshot snap = GetCurrentTargetSnapshot();
        if (snap.valid)
            return snap.aimPos;
        return silentAimBone;
    }

    void UpdateInput()
    {
        settings.toggleKey.handleToggle();
    }

    void RunAimbot()
    {
        if (!settings.toggleKey.isToggled())
        {
            ClearLockedTarget();
            return;
        }

        if (settings.holdOnly && !settings.holdKey.isDown())
        {
            ClearLockedTarget();
            return;
        }

        if (G::localPlayer == nullptr)
        {
            ClearLockedTarget();
            return;
        }

        app::Vector3 localEyePos = G::localPlayer->fields.m_eyePosition;
        app::LocalPlayerAgent* localPlayerAgent = reinterpret_cast<app::LocalPlayerAgent*>(G::localPlayer);
        app::Vector3 playerForwardVec = app::FPSCamera_get_Forward(localPlayerAgent->fields.m_FPSCamera, NULL);

        auto aimSnap = Enemy::enemiesReady.load();
        if (!aimSnap || aimSnap->empty())
        {
            ClearLockedTarget();
            return;
        }

        const bool allowArmor = IsArmorAllowed();
        const float halfFov = settings.aimFov * 0.5f;
        const int32_t bulletRayMask = GetBulletRayMask(settings.visibleOnly);

        struct EnemyCandidate
        {
            Enemy::EnemyInfo* info;
            float health;
            float distance;
            float minAngle;
        };

        static std::vector<EnemyCandidate> candidates;
        candidates.clear();
        candidates.reserve(aimSnap->size());

        for (auto& enemyPtr : *aimSnap)
        {
            Enemy::EnemyInfo* enemyInfo = enemyPtr.get();
            if (IsEnemySkipped(enemyInfo))
                continue;

            // Quick pre-filter: must have at least one active, allowed limb inside FOV
            float minAngle = 999.0f;
            bool hasAnyCandidateLimb = false;
            for (int bi = 0; bi < enemyInfo->damageableBoneCount; bi++)
            {
                const Enemy::Bone& bone = enemyInfo->damageableBones[bi];
                if (!IsLimbDamageableCandidate(bone, allowArmor))
                    continue;
                if (settings.visibleOnly && !bone.visible)
                    continue;

                app::Vector3 delta = Math::Vector3Sub(bone.position, localEyePos);
                float angle = Math::Vector3AngleDeg(playerForwardVec, delta);
                if (angle <= halfFov)
                {
                    hasAnyCandidateLimb = true;
                    if (angle < minAngle)
                        minAngle = angle;
                }
            }

            if (!hasAnyCandidateLimb)
                continue;

            auto syncedDmg = reinterpret_cast<app::Dam_SyncedDamageBase*>(enemyInfo->enemyAgent->fields.Damage);
            candidates.push_back({
                enemyInfo,
                syncedDmg->fields._Health_k__BackingField,
                enemyInfo->distance,
                minAngle
            });
        }

        if (candidates.empty())
        {
            ClearLockedTarget();
            return;
        }

        switch (settings.priority)
        {
            case Health:
                std::sort(candidates.begin(), candidates.end(), [](const EnemyCandidate& lhs, const EnemyCandidate& rhs) {
                    return lhs.health < rhs.health;
                });
                break;
            case Distance:
                std::sort(candidates.begin(), candidates.end(), [](const EnemyCandidate& lhs, const EnemyCandidate& rhs) {
                    return lhs.distance < rhs.distance;
                });
                break;
            case FOV:
                std::sort(candidates.begin(), candidates.end(), [](const EnemyCandidate& lhs, const EnemyCandidate& rhs) {
                    return lhs.minAngle < rhs.minAngle;
                });
                break;
        }

        struct LimbCandidate
        {
            int index;
            int tier;
            float health; // in steps of 0.01, so that the sort can treat almost equal ones as equal
            float angle;
        };
        LimbCandidate limbCands[Enemy::MAX_DAMAGEABLE_BONES];

        bool foundEnemy = false;
        for (const auto& cand : candidates)
        {
            Enemy::EnemyInfo* enemyInfo = cand.info;
            int limbCandCount = 0;

            for (int bi = 0; bi < enemyInfo->damageableBoneCount; bi++)
            {
                const Enemy::Bone& bone = enemyInfo->damageableBones[bi];
                if (!IsLimbDamageableCandidate(bone, allowArmor))
                    continue;
                if (settings.visibleOnly && !bone.visible)
                    continue;

                app::Vector3 boneDelta = Math::Vector3Sub(bone.position, localEyePos);
                float angle = Math::Vector3AngleDeg(playerForwardVec, boneDelta);
                if (angle > halfFov)
                    continue;

                limbCands[limbCandCount++] = {
                    bi,
                    GetLimbTier(bone.limbType),
                    roundf(bone.health * 100.0f),
                    angle
                };
            }

            if (limbCandCount == 0)
                continue;

            // Sort limbs best-first: Weakspot > Normal > Armor, then higher limb HP (avoids overkill
            // waste on partially damaged clamped tumors), then closest angle to crosshair.
            std::sort(limbCands, limbCands + limbCandCount, [](const LimbCandidate& a, const LimbCandidate& b) {
                if (a.tier != b.tier)
                    return a.tier > b.tier;
                if (a.health != b.health)
                    return a.health > b.health;
                return a.angle < b.angle;
            });

            int chosenIdx = -1;
            app::Vector3 chosenAimPos{};
            app::Vector3 chosenHitPos{};
            app::eLimbDamageType__Enum chosenHitLimbType = app::eLimbDamageType__Enum::Normal;
            bool chosenUsedOutward = false;

            for (int ci = 0; ci < limbCandCount; ci++)
            {
                const Enemy::Bone& bone = enemyInfo->damageableBones[limbCands[ci].index];

                if (settings.magicBullet)
                {
                    // Magic bullet teleports the shot origin near the target collider, so it does
                    // not need unobstructed LOS past the enemy's own front armor.
                    chosenIdx = limbCands[ci].index;
                    chosenAimPos = bone.position;
                    chosenHitPos = bone.position;
                    chosenHitLimbType = bone.limbType;
                    chosenUsedOutward = false;
                    break;
                }
                else
                {
                    // Normal aimbot & non-magic silent aim: verify a bullet fired from eyePos
                    // actually hits this limb first instead of bouncing off Armor or a wall.
                    app::Vector3 aimPt{};
                    app::Vector3 hitPt{};
                    app::eLimbDamageType__Enum hitType = bone.limbType;
                    bool usedOutward = false;
                    if (CheckBulletCanHitLimb(localEyePos, enemyInfo, bone, allowArmor, bulletRayMask,
                                              aimPt, usedOutward, &hitPt, &hitType))
                    {
                        chosenIdx = limbCands[ci].index;
                        chosenAimPos = aimPt;
                        chosenHitPos = hitPt;
                        chosenHitLimbType = hitType;
                        chosenUsedOutward = usedOutward;
                        break;
                    }
                }
            }

            if (chosenIdx == -1)
                continue;

            const Enemy::Bone& bestBone = enemyInfo->damageableBones[chosenIdx];
            const bool canReachHitPoint = CanBulletReachPoint(localEyePos, chosenHitPos, bestBone.colliderInstanceId);

            if (settings.silentAim)
            {
                std::lock_guard<std::mutex> lock(G::enemyAimMtx);
                silentAimBone = chosenAimPos;
                targetEnemy = enemyInfo->enemyAgent;
                targetLimb = bestBone.limbPtr;
                targetCollider = bestBone.colliderPtr;
                targetColliderId = bestBone.colliderInstanceId;
                targetBodyCenter = enemyInfo->bodyCenter;
                targetBoundsRadius = bestBone.boundsRadius;
                targetUseOutwardOffset = chosenUsedOutward;
                isSilentAiming = true;
                expectedHitPoint = chosenHitPos;
                expectedHitLimbType = chosenHitLimbType;
                hasExpectedHitPoint = canReachHitPoint;
            }
            else
            {
                {
                    std::lock_guard<std::mutex> lock(G::enemyAimMtx);
                    isSilentAiming = false;
                    targetEnemy = nullptr;
                    targetLimb = nullptr;
                    targetCollider = nullptr;
                    targetColliderId = 0;
                    targetUseOutwardOffset = false;
                    expectedHitPoint = chosenHitPos;
                    expectedHitLimbType = chosenHitLimbType;
                    hasExpectedHitPoint = canReachHitPoint;
                }
                app::Vector3 boneVec = Math::Vector3Sub(chosenAimPos, localEyePos);
                app::Vector3 aimVec = app::Vector3_Lerp(boneVec, playerForwardVec, settings.smoothing, NULL);
                app::FPSCamera_SetLookDirection(localPlayerAgent->fields.m_FPSCamera, aimVec, NULL);
            }
            foundEnemy = true;
            break;
        }

        if (!foundEnemy)
        {
            ClearLockedTarget();
        }
    }
    
    bool IsLockedTarget(app::EnemyAgent* enemy)
    {
        if (enemy == nullptr)
            return false;
        return isSilentAiming && targetEnemy == enemy;
    }
}
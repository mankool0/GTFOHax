#include "aimbot.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <string>
#include <string_view>
#include "enemy.h"
#include "player.h"
#include "freecam.h"
#include "config/config.h"
#include "utils/math.h"

namespace Aimbot
{
    Settings settings;
    app::Vector3 silentAimBone;
    bool isSilentAiming = false;
    app::EnemyAgent* targetEnemy = nullptr;
    static std::atomic<app::EnemyAgent*> lockedEnemy{ nullptr }; // the same, but in every mode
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

        if (enemyInfo->damageableBoneCount <= 0)
            return true;

        return false;
    }

    static inline int32_t GetBulletRayMask(bool checkWalls)
    {
        auto staticFields = (*app::LayerManager__TypeInfo)->static_fields;
        return checkWalls ? staticFields->MASK_BULLETWEAPON_RAY : staticFields->MASK_ENEMY_DAMAGABLE;
    }

    static bool CheckBulletCanHitLimb(const app::Vector3& eyePos,
                                      const Enemy::EnemyInfo* enemyInfo,
                                      const Enemy::Bone& bone,
                                      bool allowArmor,
                                      int32_t rayMask,
                                      app::Vector3& outAimPos,
                                      bool& outUsedOutwardOffset)
    {
        auto tryPoint = [&](const app::Vector3& pt) -> bool {
            app::Vector3 delta = Math::Vector3Sub(pt, eyePos);
            float distSq = delta.x * delta.x + delta.y * delta.y + delta.z * delta.z;
            if (distSq <= 1e-6f)
                return true;
            float dist = sqrtf(distSq);
            if (dist <= bone.boundsRadius + 0.08f)
                return true; // Point-blank inside/touching target collider

            app::Vector3 dir = { delta.x / dist, delta.y / dist, delta.z / dist };
            app::RaycastHit hit{};
            if (!app::Physics_Raycast_5(eyePos, dir, &hit, dist + bone.boundsRadius + 0.5f, rayMask, NULL))
                return false;

            if (bone.colliderInstanceId != 0 && hit.m_Collider == bone.colliderInstanceId)
                return true;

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
                        return GetLimbTier(other.limbType) >= targetTier;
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
        lockedEnemy = nullptr;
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
        if (!settings.hitGhostEnabled || settings.GetMode() != AimMode::MagicBullet)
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
        if (!settings.bulletRayEnabled || settings.GetMode() != AimMode::MagicBullet)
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

        Enemy::EnemyInfo* matchedInfo = nullptr;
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

        // There may be a newer snapshot since RunAimbot chose this enemy
        if (!matchedInfo->aimbotLimbsValid && G::localPlayer)
            Enemy::ValidateAimbotLimbs(matchedInfo, G::localPlayer->fields.m_eyePosition);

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
            if (useOutward && settings.GetMode() != AimMode::MagicBullet)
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
            if (settings.GetMode() != AimMode::MagicBullet && G::localPlayer != nullptr)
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

    MagicBulletShot FindMagicBulletShot(const ActiveTargetSnapshot& snap, int32_t rayMask)
    {
        MagicBulletShot shot;

        // Ensure origin stays strictly outside the target collider (e.g. Kraken weakspots
        // have ~0.54m world radius; starting inside a collider misses it in PhysX).
        const float tightOffset = snap.boundsRadius + 0.08f;
        const float userSafeOffset = (std::max)(settings.magicBulletOffset, tightOffset);

        auto getEnemyHorizDir = [&](app::Vector3& outDir) -> bool {
            if (!snap.enemy)
                return false;
            app::Vector3 dir = Enemy::GetEnemyMovementDirection(snap.enemy);
            if (dir.x != 0.0f || dir.z != 0.0f)
            {
                outDir = { dir.x, 0.0f, dir.z };
                return true;
            }
            app::Transform* enemyTransform = app::Component_1_get_transform(
                reinterpret_cast<app::Component_1*>(snap.enemy), NULL);
            if (enemyTransform != nullptr)
            {
                dir = app::Transform_get_forward(enemyTransform, NULL);
                float len = sqrtf(dir.x * dir.x + dir.z * dir.z);
                if (len > 0.001f)
                {
                    outDir = { dir.x / len, 0.0f, dir.z / len };
                    return true;
                }
            }
            return false;
        };

        // Unit vector pointing FROM target center TOWARD the user-preferred shot origin
        app::Vector3 preferredFromDir = { 0.0f, 1.0f, 0.0f };
        switch (settings.magicBulletDirection)
        {
            case MagicBulletDirection::FromAbove:
            default:
                preferredFromDir = { 0.0f, 1.0f, 0.0f };
                break;
            case MagicBulletDirection::FromFront:
            {
                app::Vector3 enemyDir{};
                if (getEnemyHorizDir(enemyDir))
                    preferredFromDir = enemyDir;
                break;
            }
            case MagicBulletDirection::FromBehind:
            {
                app::Vector3 enemyDir{};
                if (getEnemyHorizDir(enemyDir))
                    preferredFromDir = { -enemyDir.x, 0.0f, -enemyDir.z };
                break;
            }
            case MagicBulletDirection::FromPlayer:
            {
                if (G::localPlayer != nullptr)
                {
                    app::Vector3 toPlayer = Math::Vector3Sub(G::localPlayer->fields.m_eyePosition, snap.colliderCenter);
                    float len = sqrtf(toPlayer.x * toPlayer.x + toPlayer.y * toPlayer.y + toPlayer.z * toPlayer.z);
                    if (len > 0.001f)
                        preferredFromDir = { toPlayer.x / len, toPlayer.y / len, toPlayer.z / len };
                }
                break;
            }
        }

        // Outward radial normal from enemy body center through the target limb/tumor
        app::Vector3 outwardDir = { 0.0f, 0.0f, 0.0f };
        bool hasOutwardDir = false;
        {
            app::Vector3 radial = Math::Vector3Sub(snap.colliderCenter, snap.bodyCenter);
            float rLen = sqrtf(radial.x * radial.x + radial.y * radial.y + radial.z * radial.z);
            if (rLen > 0.01f)
            {
                outwardDir = { radial.x / rLen, radial.y / rLen, radial.z / rLen };
                hasOutwardDir = true;
            }
        }

        shot.origin = {
            snap.colliderCenter.x + preferredFromDir.x * userSafeOffset,
            snap.colliderCenter.y + preferredFromDir.y * userSafeOffset,
            snap.colliderCenter.z + preferredFromDir.z * userSafeOffset
        };
        shot.dir = { -preferredFromDir.x, -preferredFromDir.y, -preferredFromDir.z };
        shot.offset = userSafeOffset;

        auto tryMagicOrigin = [&](const app::Vector3& fromDir, float distOffset, const app::Vector3& aimPt) -> bool {
            float dirLen = sqrtf(fromDir.x * fromDir.x + fromDir.y * fromDir.y + fromDir.z * fromDir.z);
            if (dirLen < 1e-4f)
                return false;
            app::Vector3 unitFrom = { fromDir.x / dirLen, fromDir.y / dirLen, fromDir.z / dirLen };
            app::Vector3 candOrigin = {
                aimPt.x + unitFrom.x * distOffset,
                aimPt.y + unitFrom.y * distOffset,
                aimPt.z + unitFrom.z * distOffset
            };
            app::Vector3 candDir = { -unitFrom.x, -unitFrom.y, -unitFrom.z };

            if (snap.colliderInstanceId != 0)
            {
                app::RaycastHit hit{};
                if (!app::Physics_Raycast_5(candOrigin, candDir, &hit, distOffset + snap.boundsRadius + 0.5f, rayMask, NULL))
                    return false;
                if (hit.m_Collider != snap.colliderInstanceId)
                    return false;
            }

            shot.origin = candOrigin;
            shot.dir = candDir;
            shot.offset = distOffset;
            return true;
        };

        bool foundCleanShot = tryMagicOrigin(preferredFromDir, userSafeOffset, snap.colliderCenter);
        if (!foundCleanShot && userSafeOffset > tightOffset + 0.02f)
            foundCleanShot = tryMagicOrigin(preferredFromDir, tightOffset, snap.colliderCenter);

        // If the chosen direction was blocked by the enemy's own Armor or a wall,
        // try shooting inward along the tumor's outward normal, then cardinal fallbacks.
        if (!foundCleanShot && hasOutwardDir)
        {
            foundCleanShot = tryMagicOrigin(outwardDir, tightOffset, snap.colliderCenter);
            if (!foundCleanShot)
                foundCleanShot = tryMagicOrigin(outwardDir, tightOffset + 0.25f, snap.colliderCenter);
        }

        if (!foundCleanShot)
        {
            static const app::Vector3 kFallbackDirs[6] = {
                { 0.0f,  1.0f,  0.0f },
                { 0.0f, -1.0f,  0.0f },
                { 1.0f,  0.0f,  0.0f },
                {-1.0f,  0.0f,  0.0f },
                { 0.0f,  0.0f,  1.0f },
                { 0.0f,  0.0f, -1.0f }
            };
            for (const auto& fd : kFallbackDirs)
            {
                if (tryMagicOrigin(fd, tightOffset, snap.colliderCenter))
                {
                    foundCleanShot = true;
                    break;
                }
            }
        }

        // Last resort for deeply embedded tumors: aim at outer-surface point along outward normal
        if (!foundCleanShot && hasOutwardDir && snap.boundsRadius > 0.02f)
        {
            float shift = snap.boundsRadius * 0.45f;
            app::Vector3 surfacePt = {
                snap.colliderCenter.x + outwardDir.x * shift,
                snap.colliderCenter.y + outwardDir.y * shift,
                snap.colliderCenter.z + outwardDir.z * shift
            };
            tryMagicOrigin(outwardDir, snap.boundsRadius * 0.65f + 0.08f, surfacePt);
        }

        return shot;
    }

    // Only BulletWeapon.Fire and Shotgun.Fire shoot the bullets that the aimbot redirects
    enum class GunType
    {
        None,
        Bullet,
        Shotgun,
    };

    static GunType GetGunType(app::ItemEquippable* item)
    {
        if (item == nullptr)
            return GunType::None;

        static Il2CppClass* lastClass = nullptr;
        static GunType lastType = GunType::None;

        Il2CppClass* itemClass = reinterpret_cast<Il2CppClass*>(item->klass);
        if (itemClass == lastClass)
            return lastType;

        lastClass = itemClass;
        lastType = GunType::None;
        for (Il2CppClass* klass = itemClass; klass != nullptr; klass = il2cpp_class_get_parent(klass))
        {
            const std::string_view name = il2cpp_class_get_name(klass);
            if (name == "Shotgun")
                lastType = GunType::Shotgun;
            else if (name == "BulletWeapon")
                lastType = GunType::Bullet;
            else
                continue;
            break;
        }
        return lastType;
    }

    // Follow the shot that the wielded gun would fire now, the same way that the game and
    // hkWeapon_CastWeaponRay_1 do it, but without spread.
    static bool PredictShot(app::LocalPlayerAgent* localPlayerAgent, app::Vector3& outPos, app::eLimbDamageType__Enum& outLimbType)
    {
        auto inventory = localPlayerAgent->fields._.Inventory;
        app::FPSCamera* camera = localPlayerAgent->fields.m_FPSCamera;
        if (!inventory || !camera)
            return false;

        const GunType gunType = GetGunType(inventory->fields.m_wieldedItem);
        if (gunType == GunType::None)
            return false;

        app::Vector3 origin{};
        app::Vector3 dir{};
        if (gunType == GunType::Shotgun)
        {
            app::Transform* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), NULL);
            app::Transform_get_position_Injected(transform, &origin, NULL);
            dir = app::Transform_get_forward(transform, NULL);
        }
        else
        {
            origin = camera->fields.m_currentHolderPosition;
            dir = Math::Vector3Sub(camera->fields._CameraRayPos_k__BackingField, origin);
        }

        const int32_t rayMask = GetBulletRayMask(true);
        if (settings.silentAim)
        {
            const ActiveTargetSnapshot snap = GetCurrentTargetSnapshot();
            if (!snap.valid)
                return false;

            if (settings.GetMode() == AimMode::MagicBullet)
            {
                const MagicBulletShot shot = FindMagicBulletShot(snap, rayMask);
                origin = shot.origin;
                dir = shot.dir;
            }
            else
            {
                dir = Math::Vector3Sub(snap.aimPos, origin);
            }
        }

        const float len = sqrtf(dir.x * dir.x + dir.y * dir.y + dir.z * dir.z);
        if (len < 1e-4f)
            return false;
        dir = { dir.x / len, dir.y / len, dir.z / len };

        const float range = reinterpret_cast<app::BulletWeapon*>(inventory->fields.m_wieldedItem)->fields._.MaxRayDist;
        app::RaycastHit hit{};
        if (!app::Physics_Raycast_5(origin, dir, &hit, range, rayMask, NULL) || hit.m_Collider == 0)
            return false;

        auto enemies = Enemy::enemiesReady.load();
        if (!enemies)
            return false;

        for (const auto& enemyInfo : *enemies)
        {
            if (!enemyInfo)
                continue;
            if (!enemyInfo->aimbotLimbsValid)
            {
                // Not one that RunAimbot looked at, but the shot can still hit it on the way
                const app::Vector3 delta = Math::Vector3Sub(hit.m_Point, enemyInfo->rootPosition);
                const float radius = enemyInfo->limbRadius + 2.0f;
                if (Math::DotProduct(delta, delta) > radius * radius || IsEnemySkipped(enemyInfo.get()))
                    continue;
                Enemy::ValidateAimbotLimbs(enemyInfo.get(), localPlayerAgent->fields._.m_eyePosition);
            }
            for (int i = 0; i < enemyInfo->damageableBoneCount; i++)
            {
                const Enemy::Bone& bone = enemyInfo->damageableBones[i];
                if (bone.colliderInstanceId == hit.m_Collider)
                {
                    outPos = hit.m_Point;
                    outLimbType = bone.limbType;
                    return true;
                }
            }
        }
        return false;
    }

    static void UpdateExpectedHitPoint(app::LocalPlayerAgent* localPlayerAgent)
    {
        app::Vector3 pos{};
        app::eLimbDamageType__Enum limbType = app::eLimbDamageType__Enum::Normal;
        const bool hits = settings.hitPointMarker && PredictShot(localPlayerAgent, pos, limbType);

        std::lock_guard<std::mutex> lock(G::enemyAimMtx);
        hasExpectedHitPoint = hits;
        expectedHitPoint = pos;
        expectedHitLimbType = limbType;
    }

    void UpdateInput()
    {
        Config::HandleToggle(settings.toggleKey, "aimbot_enemy_aimbot");
    }

    void RunAimbot()
    {
        if (!settings.toggleKey.isToggled() || FreeCam::IsFlying())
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

        // Once it has a target, it keeps it while it can be shot, also when another enemy would be the better choice now.
        // Without a key to hold, silent aim has no moment to choose another one, so there it follows the crosshair.
        const bool keepsTarget = settings.holdOnly || settings.GetMode() == AimMode::MoveCamera;
        app::EnemyAgent* const keptEnemy = keepsTarget ? lockedEnemy.load() : nullptr;
        static std::chrono::steady_clock::time_point lastClearShot; // at the kept enemy
        const auto now = std::chrono::steady_clock::now();

        // Validating the limbs of an enemy is expensive, and there can be hundreds of enemies in a level. So take them
        // best first, and stop at the first one that can be hit. For the FOV priority the angle to the closest limb is
        // only known after validating, so an enemy first comes up at the smallest angle it could have, and then
        // goes back in with the real one.
        struct EnemyCandidate
        {
            Enemy::EnemyInfo* info;
            float key;      // what the priority sorts by, lowest first
            bool exact;     // false if the key is a lower bound
        };
        auto isWorse = [](const EnemyCandidate& lhs, const EnemyCandidate& rhs) {
            if (lhs.key != rhs.key)
                return lhs.key > rhs.key;
            return lhs.info->distance > rhs.info->distance;
        };

        static std::vector<EnemyCandidate> candidates; // a heap, the best one on top
        candidates.clear();
        candidates.reserve(aimSnap->size());

        for (auto& enemyPtr : *aimSnap)
        {
            Enemy::EnemyInfo* enemyInfo = enemyPtr.get();
            if (IsEnemySkipped(enemyInfo))
                continue;

            // Hitbox centers can be further out than the limbs, and the enemy moved since the refresh
            const float radius = enemyInfo->limbRadius + 1.5f;
            const app::Vector3 delta = Math::Vector3Sub(enemyInfo->rootPosition, localEyePos);
            const float dist = sqrtf(Math::DotProduct(delta, delta));
            float minAngle = 0.0f;
            if (dist > radius)
                minAngle = (std::max)(0.0f, Math::Vector3AngleDeg(playerForwardVec, delta) - asinf(radius / dist) * 57.29577951308232f);
            if (minAngle > halfFov)
                continue;

            if (enemyInfo->enemyAgent == keptEnemy)
            {
                candidates.push_back({ enemyInfo, -1.0f, true }); // comes first
                continue;
            }

            switch (settings.priority)
            {
                case Health:
                {
                    auto syncedDmg = reinterpret_cast<app::Dam_SyncedDamageBase*>(enemyInfo->enemyAgent->fields.Damage);
                    candidates.push_back({ enemyInfo, syncedDmg->fields._Health_k__BackingField, true });
                    break;
                }
                case Distance:
                    candidates.push_back({ enemyInfo, enemyInfo->distance, true });
                    break;
                case FOV:
                    candidates.push_back({ enemyInfo, minAngle, false });
                    break;
            }
        }
        std::make_heap(candidates.begin(), candidates.end(), isWorse);

        struct LimbCandidate
        {
            int index;
            int tier;
            float health; // in steps of 0.01, so that the sort can treat almost equal ones as equal
            float angle;
        };
        LimbCandidate limbCands[Enemy::MAX_DAMAGEABLE_BONES];

        bool foundEnemy = false;
        while (!candidates.empty())
        {
            std::pop_heap(candidates.begin(), candidates.end(), isWorse);
            const EnemyCandidate cand = candidates.back();
            candidates.pop_back();

            Enemy::EnemyInfo* enemyInfo = cand.info;
            if (!enemyInfo->aimbotLimbsValid)
                Enemy::ValidateAimbotLimbs(enemyInfo, localEyePos);

            int limbCandCount = 0;
            float minAngle = 999.0f;
            const auto findLimbs = [&](bool visibleOnly)
            {
                limbCandCount = 0;
                for (int bi = 0; bi < enemyInfo->damageableBoneCount; bi++)
                {
                    const Enemy::Bone& bone = enemyInfo->damageableBones[bi];
                    if (!IsLimbDamageableCandidate(bone, allowArmor))
                        continue;
                    if (visibleOnly && !bone.visible)
                        continue;

                    app::Vector3 boneDelta = Math::Vector3Sub(bone.position, localEyePos);
                    float angle = Math::Vector3AngleDeg(playerForwardVec, boneDelta);
                    if (angle > halfFov)
                        continue;

                    minAngle = (std::min)(minAngle, angle);
                    limbCands[limbCandCount++] = {
                        bi,
                        GetLimbTier(bone.limbType),
                        roundf(bone.health * 100.0f),
                        angle
                    };
                }

                // Sort limbs best-first: Weakspot > Normal > Armor, then higher limb HP (avoids overkill
                // waste on partially damaged clamped tumors), then closest angle to crosshair.
                std::sort(limbCands, limbCands + limbCandCount, [](const LimbCandidate& a, const LimbCandidate& b) {
                    if (a.tier != b.tier)
                        return a.tier > b.tier;
                    if (a.health != b.health)
                        return a.health > b.health;
                    return a.angle < b.angle;
                });
            };
            findLimbs(settings.visibleOnly);

            // Another enemy or a pillar in between for a moment isn't a reason to change the target
            const bool keepCovered = enemyInfo->enemyAgent == keptEnemy && now - lastClearShot < std::chrono::milliseconds(500);
            if (limbCandCount == 0 && !keepCovered)
                continue;

            if (!cand.exact)
            {
                candidates.push_back({ enemyInfo, minAngle, true });
                std::push_heap(candidates.begin(), candidates.end(), isWorse);
                continue;
            }

            int chosenIdx = -1;
            app::Vector3 chosenAimPos{};
            bool chosenUsedOutward = false;

            for (int ci = 0; ci < limbCandCount; ci++)
            {
                const Enemy::Bone& bone = enemyInfo->damageableBones[limbCands[ci].index];

                if (settings.GetMode() == AimMode::MagicBullet)
                {
                    // Magic bullet teleports the shot origin near the target collider, so it does
                    // not need unobstructed LOS past the enemy's own front armor.
                    chosenIdx = limbCands[ci].index;
                    chosenAimPos = bone.position;
                    chosenUsedOutward = false;
                    break;
                }
                else
                {
                    // Normal aimbot & non-magic silent aim: verify a bullet fired from eyePos
                    // actually hits this limb first instead of bouncing off Armor or a wall.
                    app::Vector3 aimPt{};
                    bool usedOutward = false;
                    if (CheckBulletCanHitLimb(localEyePos, enemyInfo, bone, allowArmor, bulletRayMask,
                                              aimPt, usedOutward))
                    {
                        chosenIdx = limbCands[ci].index;
                        chosenAimPos = aimPt;
                        chosenUsedOutward = usedOutward;
                        break;
                    }
                }
            }

            if (chosenIdx != -1)
            {
                lastClearShot = now;
            }
            else
            {
                if (keepCovered)
                    findLimbs(false);
                if (!keepCovered || limbCandCount == 0)
                    continue;
                chosenIdx = limbCands[0].index;
                chosenAimPos = enemyInfo->damageableBones[chosenIdx].position;
            }

            const Enemy::Bone& bestBone = enemyInfo->damageableBones[chosenIdx];
            lockedEnemy = enemyInfo->enemyAgent;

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
                }
                app::Vector3 aimVec = Math::Vector3Sub(chosenAimPos, localEyePos);
                if (settings.smoothing > 0.0f)
                    aimVec = Math::TurnTowards(playerForwardVec, aimVec, settings.GetTurnSpeed() * app::Time_get_deltaTime(NULL));
                app::FPSCamera_SetLookDirection(localPlayerAgent->fields.m_FPSCamera, aimVec, NULL);
            }
            foundEnemy = true;
            break;
        }

        if (foundEnemy)
            UpdateExpectedHitPoint(localPlayerAgent);
        else
            ClearLockedTarget();
    }
    
    bool IsLockedTarget(app::EnemyAgent* enemy)
    {
        return enemy != nullptr && lockedEnemy == enemy;
    }
}
#pragma once
#include "globals.h"
#include "InputUtil.h"
#include <algorithm>
#include <vector>
#include <chrono>
#include <map>
#include "enemy.h"

namespace Aimbot
{
    // Hit ghost effect - shows a fading skeleton at hit location
    struct HitGhost
    {
        app::Vector3 skeletonPositions[64];
        bool hasBone[64];
        std::chrono::steady_clock::time_point hitTime;  // When the hit occurred
        float duration;  // How long to display (seconds)
        
        HitGhost(const std::map<app::HumanBodyBones__Enum, Enemy::Bone>& bones, float duration = 0.3f)
            : hitTime(std::chrono::steady_clock::now()), duration(duration)
        {
            memset(hasBone, 0, sizeof(hasBone));
            for (const auto& [boneType, bone] : bones)
            {
                int idx = static_cast<int>(boneType);
                if (idx >= 0 && idx < 64)
                {
                    skeletonPositions[idx] = bone.position;
                    hasBone[idx] = true;
                }
            }
        }
        
        // Get alpha (1.0 = fully visible, 0.0 = invisible)
        float GetAlpha() const
        {
            auto now = std::chrono::steady_clock::now();
            float elapsed = std::chrono::duration<float>(now - hitTime).count();
            if (elapsed >= duration) return 0.0f;
            return 1.0f - (elapsed / duration);
        }
        
        bool IsExpired() const
        {
            return GetAlpha() <= 0.0f;
        }
    };
    
    extern std::vector<HitGhost> hitGhosts;
    extern std::mutex hitGhostMtx;
    
    // Add a new hit ghost
    void AddHitGhost(const std::map<app::HumanBodyBones__Enum, Enemy::Bone>& bones);
    // Clean up expired ghosts
    void CleanupHitGhosts();
    // Render all hit ghosts
    void RenderHitGhosts();
    // Check if an enemy is the current aimbot target
    bool IsLockedTarget(app::EnemyAgent* enemy);
    
    // Bullet ray effect - shows the bullet trajectory for magic bullet
    struct BulletRay
    {
        app::Vector3 startPos;   // Player eye position
        app::Vector3 endPos;     // Target position
        std::chrono::steady_clock::time_point fireTime;  // When the shot was fired
        float duration;          // How long to display (seconds)
        
        BulletRay(app::Vector3 start, app::Vector3 end, float duration = 0.5f)
            : startPos(start), endPos(end), fireTime(std::chrono::steady_clock::now()), duration(duration) {}
        
        // Get alpha (1.0 = fully visible, 0.0 = invisible)
        float GetAlpha() const
        {
            auto now = std::chrono::steady_clock::now();
            float elapsed = std::chrono::duration<float>(now - fireTime).count();
            if (elapsed >= duration) return 0.0f;
            return 1.0f - (elapsed / duration);
        }
        
        bool IsExpired() const
        {
            return GetAlpha() <= 0.0f;
        }
    };
    
    extern std::vector<BulletRay> bulletRays;
    extern std::mutex bulletRayMtx;
    
    // Add a new bullet ray
    void AddBulletRay(app::Vector3 startPos, app::Vector3 endPos);
    // Clean up expired rays
    void CleanupBulletRays();
    // Render all bullet rays
    void RenderBulletRays();
    struct Angle
    {
        float yaw, yitch = 0.0f;
    };

    //static const char* AimTypeItems[] = { "Best", "Bone" };
    //enum AimType
    //{
    //    Best = 0,
    //    Bone,
    //};

    enum EnemyPriority
    {
        Health = 0,
        Distance,
        FOV,
    };
    
    // Magic bullet shooting direction options
    enum MagicBulletDirection
    {
        FromAbove = 0,   // Default: shoot from above the target, downward
        FromFront,       // Shoot from enemy's front (movement direction)
        FromBehind,      // Shoot from enemy's back (opposite to movement direction)
        FromPlayer,      // Shoot from player's direction toward enemy
    };

    enum class AimMode
    {
        MoveCamera,
        Silent,      // redirects the shots
        MagicBullet, // also fires them from next to the target
    };

    constexpr float MAX_SMOOTHING = 0.99f;

    struct Settings
    {
        KeyBindToggle toggleKey;
        bool holdOnly = false;
        KeyBind holdKey;
        bool silentAim = true;
        bool magicBullet = false; // does nothing without silentAim, so use GetMode
        MagicBulletDirection magicBulletDirection = MagicBulletDirection::FromAbove;
        float magicBulletOffset = 0.5f;  // Distance offset from target
        bool hitGhostEnabled = true;      // Show hit ghost effect
        float hitGhostDuration = 0.6f;    // Duration in seconds
        ImVec4 hitGhostColor = ImVec4(1.0f, 0.2f, 0.2f, 1.0f);  // Red color for hit ghost
        float hitGhostThickness = 2.0f;   // Line thickness
        bool bulletRayEnabled = true;     // Show bullet ray trajectory
        float bulletRayDuration = 0.5f;   // Duration in seconds
        ImVec4 bulletRayColor = ImVec4(1.0f, 0.8f, 0.0f, 1.0f);  // Yellow/gold color for bullet ray
        float bulletRayThickness = 2.0f;  // Line thickness
        bool targetHighlight = true;       // Highlight locked target in ESP
        ImVec4 targetHighlightColor = ImVec4(1.0f, 0.5f, 0.0f, 1.0f);  // Orange color for locked target
        bool targetHighlightMarker = true; // Show [LOCKED] marker on target
        bool hitPointMarker = true;        // Draw an X at the expected aimbot hit point
        float hitPointSize = 6.0f;         // Half-size of the X in pixels
        float hitPointThickness = 2.0f;    // Line thickness of the X
        ImVec4 hitPointWeakspotColor = ImVec4(1.0f, 0.2f, 0.2f, 1.0f);  // Bright red for weakspot hits
        ImVec4 hitPointNormalColor   = ImVec4(0.2f, 1.0f, 0.4f, 1.0f);  // Bright green for normal limb hits
        ImVec4 hitPointArmorColor    = ImVec4(0.3f, 0.75f, 1.0f, 1.0f); // Sky blue for armor hits
        bool visibleOnly = true;
        bool aimAtArmor = false;
        float maxDistance = 250.0f;
        float smoothing = 0.0f;
        float aimFov = 15.0f;
        ImVec4 aimFovColor = ImVec4(1.0f, 1.0f, 1.0f, 1.0f);
        bool renderFOV = true;
        //AimType aimType = AimType::Best;
        EnemyPriority priority = EnemyPriority::FOV;

        // How fast the view turns to the target, in degrees per second. Without smoothing it's instant.
        float GetTurnSpeed() const { return 1000.0f * (1.0f - (std::min)(smoothing, MAX_SMOOTHING)); }
        AimMode GetMode() const { return !silentAim ? AimMode::MoveCamera : magicBullet ? AimMode::MagicBullet : AimMode::Silent; }
        void SetMode(AimMode mode)
        {
            silentAim = mode != AimMode::MoveCamera;
            magicBullet = mode == AimMode::MagicBullet;
        }
    };

    extern app::Vector3 silentAimBone;
    extern bool isSilentAiming;
    extern Settings settings;
    
    // Store the target enemy info for real-time position update during silent aim / magic bullet
    extern app::EnemyAgent* targetEnemy;
    extern app::Dam_EnemyDamageLimb* targetLimb;  // The specific damage limb being aimed at

    struct ActiveTargetSnapshot
    {
        bool valid = false;
        app::EnemyAgent* enemy = nullptr;
        app::Dam_EnemyDamageLimb* limb = nullptr;
        app::Collider* collider = nullptr;
        int32_t colliderInstanceId = 0;
        app::Vector3 aimPos = { 0.0f, 0.0f, 0.0f };
        app::Vector3 colliderCenter = { 0.0f, 0.0f, 0.0f };
        app::Vector3 bodyCenter = { 0.0f, 0.0f, 0.0f };
        float boundsRadius = 0.25f;
    };

    // Validate the currently locked target in real time on the main thread and return
    // live collider geometry for Silent Aim / Magic Bullet firing.
    ActiveTargetSnapshot GetCurrentTargetSnapshot();

    struct MagicBulletShot
    {
        app::Vector3 origin = { 0.0f, 0.0f, 0.0f };
        app::Vector3 dir = { 0.0f, 0.0f, 0.0f };
        float offset = 0.0f; // Distance from origin to the point aimed at
    };

    // Where Magic Bullet fires from to hit the target: the preferred direction if nothing is in the way,
    // otherwise the first direction that works. Main thread only.
    MagicBulletShot FindMagicBulletShot(const ActiveTargetSnapshot& snap, int32_t rayMask);

    // Get the current position of the target bone in real-time
    app::Vector3 GetCurrentTargetPosition();

    // Thread-safe getter for where a shot fired now would hit an enemy, spread aside (for ESP X marker
    // rendering). Returns false if it wouldn't hit one.
    bool GetExpectedHitPoint(app::Vector3& outPos, app::eLimbDamageType__Enum& outLimbType);

    void UpdateInput();
    void RunAimbot();
}

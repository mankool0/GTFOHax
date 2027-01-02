#pragma once
#include "globals.h"
#include "rooms.h"
#include "enemy_state.h"
#include <vector>
#include <map>
#include <unordered_map>
#include <atomic>

namespace Enemy
{
    struct Bone
    {
        app::Vector3 position = app::Vector3(0.0f, 0.0f, 0.0f);
        app::Transform* transform = nullptr; // only for the bones of the skeleton
        bool visible = false;
        bool active = false;      // Main-thread verified: not destroyed, GO active, Collider enabled, non-empty bounds
        bool damageable = false;
        bool destroyed = false;
        app::eLimbDamageType__Enum limbType = app::eLimbDamageType__Enum::Normal;
        float health = 0.0f;
        float weakspotMulti = 1.0f;
        float armorMulti = 1.0f;
        float boundsRadius = 0.25f;
        app::Dam_EnemyDamageLimb* limbPtr = nullptr;  // Pointer to the original damage limb for real-time position
        app::Collider* colliderPtr = nullptr;         // Cached Collider on the limb (resolved on main thread)
        int32_t colliderInstanceId = 0;               // Unity InstanceID of colliderPtr (matches RaycastHit.m_Collider)
    };

    static const std::vector<app::HumanBodyBones__Enum> WantedBones =
    {
        app::HumanBodyBones__Enum::Head, app::HumanBodyBones__Enum::Neck,
        app::HumanBodyBones__Enum::RightUpperArm, app::HumanBodyBones__Enum::RightLowerArm, app::HumanBodyBones__Enum::RightHand,
        app::HumanBodyBones__Enum::LeftUpperArm, app::HumanBodyBones__Enum::LeftLowerArm, app::HumanBodyBones__Enum::LeftHand,
        app::HumanBodyBones__Enum::Chest, app::HumanBodyBones__Enum::Spine, app::HumanBodyBones__Enum::Hips,
        app::HumanBodyBones__Enum::RightUpperLeg, app::HumanBodyBones__Enum::RightLowerLeg, app::HumanBodyBones__Enum::RightFoot,
        app::HumanBodyBones__Enum::LeftUpperLeg, app::HumanBodyBones__Enum::LeftLowerLeg, app::HumanBodyBones__Enum::LeftFoot
    };

    static const std::vector<app::HumanBodyBones__Enum> AllBones =
    {
        app::HumanBodyBones__Enum::Hips, app::HumanBodyBones__Enum::LeftUpperLeg, app::HumanBodyBones__Enum::RightUpperLeg,
        app::HumanBodyBones__Enum::LeftLowerLeg, app::HumanBodyBones__Enum::RightLowerLeg, app::HumanBodyBones__Enum::LeftFoot,
        app::HumanBodyBones__Enum::RightFoot, app::HumanBodyBones__Enum::Spine, app::HumanBodyBones__Enum::Chest,
        app::HumanBodyBones__Enum::UpperChest, app::HumanBodyBones__Enum::Neck, app::HumanBodyBones__Enum::Head,
        app::HumanBodyBones__Enum::LeftShoulder, app::HumanBodyBones__Enum::RightShoulder, app::HumanBodyBones__Enum::LeftUpperArm,
        app::HumanBodyBones__Enum::RightUpperArm, app::HumanBodyBones__Enum::LeftLowerArm, app::HumanBodyBones__Enum::RightLowerArm,
        app::HumanBodyBones__Enum::LeftHand, app::HumanBodyBones__Enum::RightHand, app::HumanBodyBones__Enum::LeftToes,
        app::HumanBodyBones__Enum::RightToes, app::HumanBodyBones__Enum::LeftEye, app::HumanBodyBones__Enum::RightEye,
        app::HumanBodyBones__Enum::Jaw, app::HumanBodyBones__Enum::LeftThumbProximal, app::HumanBodyBones__Enum::LeftThumbIntermediate,
        app::HumanBodyBones__Enum::LeftThumbDistal, app::HumanBodyBones__Enum::LeftIndexProximal, app::HumanBodyBones__Enum::LeftIndexIntermediate,
        app::HumanBodyBones__Enum::LeftIndexDistal, app::HumanBodyBones__Enum::LeftMiddleProximal, app::HumanBodyBones__Enum::LeftMiddleIntermediate,
        app::HumanBodyBones__Enum::LeftMiddleDistal, app::HumanBodyBones__Enum::LeftRingProximal, app::HumanBodyBones__Enum::LeftRingIntermediate,
        app::HumanBodyBones__Enum::LeftRingDistal, app::HumanBodyBones__Enum::LeftLittleProximal, app::HumanBodyBones__Enum::LeftLittleIntermediate,
        app::HumanBodyBones__Enum::LeftLittleDistal, app::HumanBodyBones__Enum::RightThumbProximal, app::HumanBodyBones__Enum::RightThumbIntermediate,
        app::HumanBodyBones__Enum::RightThumbDistal, app::HumanBodyBones__Enum::RightIndexProximal, app::HumanBodyBones__Enum::RightIndexIntermediate,
        app::HumanBodyBones__Enum::RightIndexDistal, app::HumanBodyBones__Enum::RightMiddleProximal, app::HumanBodyBones__Enum::RightMiddleIntermediate,
        app::HumanBodyBones__Enum::RightMiddleDistal, app::HumanBodyBones__Enum::RightRingProximal, app::HumanBodyBones__Enum::RightRingIntermediate,
        app::HumanBodyBones__Enum::RightRingDistal, app::HumanBodyBones__Enum::RightLittleProximal, app::HumanBodyBones__Enum::RightLittleIntermediate,
        app::HumanBodyBones__Enum::RightLittleDistal
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonHead =
    {
        app::HumanBodyBones__Enum::Head, app::HumanBodyBones__Enum::Neck
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonRightArm = 
    {
        app::HumanBodyBones__Enum::Neck, app::HumanBodyBones__Enum::RightUpperArm, app::HumanBodyBones__Enum::RightLowerArm, app::HumanBodyBones__Enum::RightHand
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonLeftArm =
    {
        app::HumanBodyBones__Enum::Neck, app::HumanBodyBones__Enum::LeftUpperArm, app::HumanBodyBones__Enum::LeftLowerArm, app::HumanBodyBones__Enum::LeftHand
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonSpine = 
    {
        app::HumanBodyBones__Enum::Neck, app::HumanBodyBones__Enum::Chest, app::HumanBodyBones__Enum::Spine, app::HumanBodyBones__Enum::Hips 
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonRightLeg = 
    {
        app::HumanBodyBones__Enum::Hips, app::HumanBodyBones__Enum::RightUpperLeg, app::HumanBodyBones__Enum::RightLowerLeg, app::HumanBodyBones__Enum::RightFoot
    };

    static std::vector<app::HumanBodyBones__Enum> const skeletonLeftLeg =
    {
        app::HumanBodyBones__Enum::Hips, app::HumanBodyBones__Enum::LeftUpperLeg, app::HumanBodyBones__Enum::LeftLowerLeg, app::HumanBodyBones__Enum::LeftFoot
    };

    static std::vector<std::vector<app::HumanBodyBones__Enum>> skeletonBones =
    {
        skeletonHead, skeletonRightArm, skeletonLeftArm, skeletonSpine, skeletonRightLeg, skeletonLeftLeg
    };

    static constexpr int MAX_DAMAGEABLE_BONES = 64;
    static constexpr uint32_t ENEMY_ID_TANK_BOSS = 47; // The Immortal (unkillable Tank_Boss in R7E1/R8A2)

    struct EnemyInfo
    {
        bool visible;
        bool isImmortal;
        bool aimbotLimbsValid;    // ValidateAimbotLimbs ran since the last UpdateEnemyVisibility
        uint32_t enemyDataID;
        app::EnemyAgent* enemyAgent;
        
        Bone bones[64];
        bool hasBone[64];

        Bone damageableBones[MAX_DAMAGEABLE_BONES];
        int  damageableBoneCount;
        Bone fallbackBone;
        app::Vector3 bodyCenter;
        // Sphere around all bones and limbs, as of the refresh
        app::Vector3 rootPosition;
        float limbRadius;
        std::string enemyObjectName;
        float distance;
        Rooms::Location location; // set by UpdateEnemyVisibility
        bool useFallback;

        // Efficient constructor
        EnemyInfo() : visible(false), isImmortal(false), aimbotLimbsValid(false), enemyDataID(0), enemyAgent(nullptr),
                      bodyCenter(0.0f, 0.0f, 0.0f), rootPosition(0.0f, 0.0f, 0.0f), limbRadius(0), distance(0), useFallback(false), damageableBoneCount(0)
        {
            memset(hasBone, 0, sizeof(hasBone));
        }

        void reset()
        {
            visible = false;
            isImmortal = false;
            aimbotLimbsValid = false;
            enemyDataID = 0;
            enemyAgent = nullptr;
            bodyCenter = app::Vector3(0.0f, 0.0f, 0.0f);
            rootPosition = app::Vector3(0.0f, 0.0f, 0.0f);
            limbRadius = 0;
            distance = 0;
            location = Rooms::Location();
            useFallback = false;
            damageableBoneCount = 0;
            enemyObjectName.clear();
            memset(hasBone, 0, sizeof(hasBone));
            // bones[] / damageableBones[] / fallbackBone
            // are written before being read again, so no reset needed here.
        }

        inline const Bone* getBone(app::HumanBodyBones__Enum boneType) const
        {
            int idx = static_cast<int>(boneType);
            if (idx >= 0 && idx < 64 && hasBone[idx])
                return &bones[idx];
            return nullptr;
        }
    };

    using EnemyVec = std::vector<std::shared_ptr<EnemyInfo>>;
    extern std::atomic<std::shared_ptr<EnemyVec>> enemies;      // pending: background thread (positions only)
    extern std::atomic<std::shared_ptr<EnemyVec>> enemiesReady; // ready: game thread visibility-annotated

    // Where everything is in one frame of the game. The refresh thread reads the bones while the game animates them, so
    // they are read again here, at the same moment as the camera. With anything else, boxes stretch and trail behind.
    struct RenderFrame
    {
        struct Pose
        {
            app::Vector3 bones[64]; // the ones that hasBone is set for
            app::Vector3 fallback;
            EnemyState::State state; // only read if it's shown
        };

        app::Matrix4x4 viewMatrix;
        std::shared_ptr<EnemyVec> enemies; // may be null
        std::vector<Pose> poses;           // one for each enemy
    };
    extern std::atomic<std::shared_ptr<const RenderFrame>> renderFrame;

    // On the main thread, after the game has animated the enemies and moved the camera
    void CaptureRenderFrame(const app::Matrix4x4& viewMatrix);

    extern std::map<std::string, int> enemyIDs;
    extern std::vector<std::string> enemyNames;
    
    // Position tracking for calculating movement direction
    struct EnemyPositionHistory
    {
        app::Vector3 previousPosition;
        app::Vector3 currentPosition;
        app::Vector3 movementDirection;  // Normalized direction
        bool hasValidDirection;
        uint32_t lastTouchFrame;
    };
    extern std::unordered_map<app::EnemyAgent*, EnemyPositionHistory> enemyPositionHistory;

    // Get the movement direction of an enemy (returns normalized vector, or zero vector if not moving).
    // Must be called from the same (main/game) thread that drives _RefreshEnemyAgents.
    app::Vector3 GetEnemyMovementDirection(app::EnemyAgent* enemy);

    void _RefreshEnemyAgents();
    void RefreshEnemyAgents();
    void UpdateEnemyVisibility();
    // Main thread only: brings the damageable limbs of a living enemy up to date (collider, position, damage type,
    // visibility). It costs several engine calls per limb, so only do it for enemies the aimbot may pick.
    void ValidateAimbotLimbs(EnemyInfo* enemyInfo, const app::Vector3& eyePos);
    // Whether any of the enemy can be on screen. A margin of 1.2 adds 20% of the screen on each side.
    bool MayBeOnScreen(const EnemyInfo* enemyInfo, const app::Matrix4x4& viewMatrix, float margin);
    void StopRefreshThread();
    void ClearLevelCaches();
    void SpawnEnemy(int id, app::AgentMode__Enum agentMode);

    // Main-thread helper: returns the Unity System.Type for UnityEngine.Collider.
    app::Type* GetColliderType();
    // Main-thread helper: validates a damage limb is alive, active in hierarchy, has an enabled
    // collider with non-empty bounds, and outputs its world-space collider center, radius, collider & ID.
    bool GetLiveLimbColliderInfo(app::Dam_EnemyDamageLimb* limb, app::Collider* cachedCollider,
                                 app::Vector3& outCenter, float& outRadius,
                                 app::Collider*& outCollider, int32_t& outInstanceId,
                                 app::GameObject** ioCachedGameObject = nullptr,
                                 int32_t cachedInstanceId = 0);
}
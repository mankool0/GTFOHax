#pragma once
#include "globals.h"

namespace Hooks
{
    void InitHooks();
    void RemoveHooks(bool fullCleanup = true);

    // After RemoveHooks: waits until no message is being handled in our WndProc. Returns false if it takes too
    // long, then the DLL must stay loaded.
    bool WaitForWndProcExit(DWORD timeoutMs);
    HRESULT __stdcall hkPresent(IDXGISwapChain* pSwapChain, UINT SyncInterval, UINT Flags);
    HRESULT __stdcall hkPresent1(IDXGISwapChain1* pSwapChain, UINT SyncInterval, UINT PresentFlags, const DXGI_PRESENT_PARAMETERS* pPresentParameters);
    HRESULT __stdcall hkResizeBuffers(IDXGISwapChain* pSwapChain, UINT BufferCount, UINT Width, UINT Height, DXGI_FORMAT NewFormat, UINT SwapChainFlags);
    void __stdcall hkExecuteCommandLists(ID3D12CommandQueue* pQueue, UINT NumCommandLists, ID3D12CommandList* const* ppCommandLists);
    bool hkDam_PlayerDamageBase_OnIncomingDamage(app::Dam_PlayerDamageBase* __this, float damage, float originalDamage, app::Agent* source, MethodInfo* method);
    void hkDam_PlayerDamageBase_ModifyInfection(app::Dam_PlayerDamageBase* __this, app::pInfection data, bool sync, bool updatePageMap, MethodInfo* method);
    void hkDam_PlayerDamageLocal_Hitreact(app::Dam_PlayerDamageLocal* __this, float damage, app::Vector3 direction, bool triggerCameraShake, bool triggerGenericDialog, bool pushPlayer, MethodInfo* method);
    app::Vector2 hkFPS_RecoilSystem_ApplyRecoil(app::FPS_RecoilSystem* __this, bool resetSimilarity, app::RecoilDataBlock* recoilData, MethodInfo* method);
    bool hkWeapon_CastWeaponRay(app::Transform* muzzle, app::Weapon_WeaponHitData** weaponRayData, int32_t altRayCastMask, MethodInfo* method);
    bool hkWeapon_CastWeaponRay_1(app::Transform* alignTransform, app::Weapon_WeaponHitData** weaponRayData, app::Vector3 originPos, int32_t altRayCastMask, MethodInfo* method);
    float hkPlayerAmmoStorage_UpdateBulletsInPack(app::PlayerAmmoStorage* __this, app::AmmoType__Enum ammoType, int32_t bulletCount, MethodInfo* method);
    void hkBulletWeapon_Fire(app::BulletWeapon* __this, bool resetRecoilSimilarity, MethodInfo* method);
    void hkShotgun_Fire(app::Shotgun* __this, bool resetRecoilSimilarity, MethodInfo* method);
    void hkGlueGun_Updatepressure(app::GlueGun* __this, app::PlayerInventoryBase_pSimpleItemSyncData* syncData, MethodInfo* method);
    void hkGlueGun_UpdateRecharging(app::GlueGun* __this, app::PlayerInventoryBase_pSimpleItemSyncData* syncData, MethodInfo* method);
    void hkHackingMinigame_TimingGrid_StartGame(app::HackingMinigame_TimingGrid* __this, MethodInfo* method);
    void hkHackingTool_UpdateHackSequence(app::HackingTool* __this, MethodInfo* method);
    void hkInteract_Hack_TriggerInteractionAction(app::Interact_Hack* __this, app::PlayerAgent* source, MethodInfo* method);
    bool hkInteract_Timed_PlayerCheckInput(app::Interact_Timed* __this, app::PlayerAgent* agent, MethodInfo* method);
    void hkCP_Bioscan_Core_Master_OnPlayerScanChangedCheckProgress(app::CP_Bioscan_Core* __this, float scanProgress, app::List_1_Player_PlayerAgent_* playersInScan, int32_t inScanMax, app::Boolean__Array* reqObjsInScan, MethodInfo* method);
    void hkCP_Bioscan_Core_Update(app::CP_Bioscan_Core* __this, MethodInfo* method);
    void hkPlayerStamina_UseStamina(app::PlayerStamina* __this, app::PlayerStamina_ActionCost cost, float deltaTime, MethodInfo* method);
    void hkPlayerStamina_LateUpdate(app::PlayerStamina* __this, MethodInfo* method);
    void hkBulletWeaponArchetype_Update(app::BulletWeaponArchetype* __this, MethodInfo* method);
    void hkMWS_ChargeUp_Enter(app::MWS_ChargeUp* __this, MethodInfo* method);
    void hkItemDataBlock_OnPostSetup(app::ItemDataBlock* __this, MethodInfo* method);
    
    void hkArtifactPickup_Core_Setup(app::ArtifactPickup_Core* __this, app::ArtifactCategory__Enum category, MethodInfo* method);
    void hkCommodityPickup_Core_Setup(app::CommodityPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkConsumablePickup_Core_Setup(app::ConsumablePickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkCarryItemPickup_Core_Setup(app::CarryItemPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkKeyItemPickup_Core_Setup(app::KeyItemPickup_Core* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkGenericSmallPickupItem_Core_Setup(app::GenericSmallPickupItem_Core* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkResourcePackPickup_Setup(app::ResourcePackPickup* __this, app::ItemDataBlock* data, MethodInfo* method);
    void hkLG_HSU_Setup(app::LG_HSU* __this, MethodInfo* method);
    void hkLG_BulkheadDoorController_Core_Setup(app::LG_BulkheadDoorController_Core* __this, MethodInfo* method);
    void hkLG_SecurityDoor_Setup(app::LG_SecurityDoor* __this, app::LG_Gate* gate, MethodInfo* method);

    void hkLG_ComputerTerminal_Setup(app::LG_ComputerTerminal* __this, app::TerminalStartStateData* startStateData, app::TerminalPlacementData* terminalPlacementData, MethodInfo* method);

    void hkGameStateManager_ChangeState(app::eGameStateName__Enum nextState, MethodInfo* method);
    
    void hkApplication_Internal_ApplicationQuit(MethodInfo* method);

    void hkCursor_set_lockState(app::CursorLockMode__Enum value, MethodInfo* method);
    void hkCursor_set_visible(bool value, MethodInfo* method);

    void hkLocalPlayerAgent_Update(app::LocalPlayerAgent* __this, MethodInfo* method);
    void hkLocalPlayerAgent_LateUpdate(app::LocalPlayerAgent* __this, MethodInfo* method);
    void hkFPSCamera_UpdateLocalPos(app::FPSCamera* __this, MethodInfo* method);
    void hkPreLitVolume_CollectCommands(app::PreLitVolume* __this, app::CommandBuffer* cmd, MethodInfo* method);
    void hkFPSCamera_OnPostRender(app::FPSCamera* __this, MethodInfo* method);
    void hkFPSCamera_OnPreCull(app::FPSCamera* __this, MethodInfo* method);
    bool hkDam_EnemyDamageBase_ProcessReceivedDamage(app::Dam_EnemyDamageBase* __this, float damage, app::Agent* damageSource,
        app::Vector3 position, app::Vector3 direction, app::ES_HitreactType__Enum hitreact, bool tryForceHitreact, int32_t limbID,
        float staggerDamageMulti, app::DamageNoiseLevel__Enum damageNoiseLevel,
        uint32_t gearCategoryId, MethodInfo* method);

    float hkArchetypeDataBlock_GetSentryDamage(app::ArchetypeDataBlock* __this, app::PlayerAgent* owner, float distance, bool targetIsTagged, MethodInfo* method);
    bool hkEnemyDetection_UpdateDirectionDistanceToTarget_Hibernate(app::EnemyDetection* __this, app::AgentTarget* agentTarget, float distanceMax, MethodInfo* method);
    bool hkScoutAntenna_CheckDetection(app::ScoutAntenna* __this, app::AgentTarget* t, MethodInfo* method);
    bool hkES_HitreactBase_PropagateHurt(app::ES_HitreactBase* __this, float chance, MethodInfo* method);
    bool hkLG_SecurityDoor_TriggerLevelEventWithDelay_d_84_MoveNext(app::LG_SecurityDoor_TriggerLevelEventWithDelay_d_84* __this, MethodInfo* method);
    void hkNoiseManager_MakeNoise(app::NM_NoiseData noiseData, MethodInfo* method);
    void hkNoiseManager_ReceiveNoise(app::pNM_NoiseData data, MethodInfo* method);
    float hkDam_EnemyDamageLimb_ApplyWeakspotAndArmorModifiers(app::Dam_EnemyDamageLimb* __this, float dam, float precisionMulti, MethodInfo* method);
    float hkDam_EnemyDamageLimb_Custom_ApplyWeakspotAndArmorModifiers(app::Dam_EnemyDamageLimb_Custom* __this, float dam, float precisionMulti, MethodInfo* method);

    void hkPreLitVolume_Update(app::PreLitVolume* __this, MethodInfo* method);
    void hkCM_SettingsInputField_Update(app::CM_SettingsInputField* __this, MethodInfo* method);
    void hkRenderPipe_CameraUpdate(app::Camera* camera, app::RenderPipe_CameraData* cameraData, MethodInfo* method);

    void hkPLOC_Downed_Enter(app::PLOC_Downed* __this, MethodInfo* method);
    void hkPLOC_Downed_Update(app::PLOC_Downed* __this, MethodInfo* method);
    void hkDam_PlayerDamageLocal_OnRevive(app::Dam_PlayerDamageLocal* __this, app::pSetHealthData data, MethodInfo* method);
    app::Vector3 hkPLOC_Base_GetHorizontalVelocityFromInput(app::PLOC_Base* __this, float moveSpeed, MethodInfo* method);

    void hkElevatorRide_Update(app::ElevatorRide* __this, MethodInfo* method);
    bool hkElevatorRide_ElevatorEnd_d_115_MoveNext(app::ElevatorRide_ElevatorEnd_d_115* __this, MethodInfo* method);
    bool hkElevatorRide_PlayerExit_d_119_MoveNext(app::ElevatorRide_PlayerExit_d_119* __this, MethodInfo* method);
    void hkLG_Factory_Update(app::LG_Factory* __this, MethodInfo* method);

    bool hkMainMenuGuiLayer_InjectSequence_d_63_MoveNext(app::MainMenuGuiLayer_InjectSequence_d_63* __this, MethodInfo* method);
    void hkCM_PageExpeditionSuccess_Update(app::CM_PageExpeditionSuccess* __this, MethodInfo* method);
    app::IEnumerator* hkCoroutineManager_SetActiveBlink(app::GameObject* go, float delay, bool endActive, bool destroyOnEnd, MethodInfo* method);
    app::Coroutine* hkCoroutineManager_RevealText(app::TextMeshPro* tmPro, float delayBefore, float delayBetween, MethodInfo* method);
    app::Coroutine* hkCoroutineManager_EaseLocalPos(app::Transform* trans, app::Vector3 sourcePos, app::Vector3 targetPos, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method);
    app::Coroutine* hkCoroutineManager_EaseLocalRot(app::Transform* trans, app::Vector3 sourceEuler, app::Vector3 targetEuler, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method);
    app::Coroutine* hkCoroutineManager_EaseLocalScale(app::Transform* trans, app::Vector3 startScale, app::Vector3 targetScale, float duration, app::DelEasingFunction* ease, app::Action* onDone, app::CoroutineManager_DelBoolCheck* checkAbort, MethodInfo* method);
}


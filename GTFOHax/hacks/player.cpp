#include "player.h"
#include "globals.h"
#include "config/config.h"
#include "tool_strength.h"

#include <iostream>

namespace Player
{
    KeyBindToggle godmodeToggleKey;
    KeyBindToggle infiAmmoToggleKey;
    KeyBindToggle infiStaminaToggleKey;
    KeyBindToggle glueInstantToggleKey;
    KeyBindToggle instaHackToggleKey;
    KeyBindToggle instantInteractToggleKey;
    KeyBindToggle instantScanToggleKey;
    KeyBindToggle soloScanToggleKey;
    KeyBindToggle autoScanToggleKey;
    KeyBindToggle showCodesToggleKey;
    KeyBindToggle fullAutoToggleKey;
    KeyBindToggle instantMeleeChargeToggleKey;
    KeyBindToggle noRecoilToggleKey;
    KeyBindToggle noSpreadToggleKey;
    KeyBindToggle noShakeToggleKey;
    KeyBindToggle noFogToggleKey;
    KeyBindToggle fullBrightToggleKey;

    KeyBindToggle speedModToggleKey;
    float speedMulti = 1.5f;

    KeyBindToggle outgoingDamageToggleKey;
    float outgoingDamageMulti  = 2.0f;
    KeyBindToggle localDamageToggleKey;
    float localDamageMulti     = 0.5f;
    KeyBindToggle teamDamageToggleKey;
    float teamDamageMulti      = 0.5f;
    KeyBindToggle forceWeakspotToggleKey;
    KeyBindToggle turretDamageToggleKey;
    float turretDamageMulti    = 2.0f;
    bool turretLocalOnly       = true;

    KeyBind giveHealthKey;
    KeyBind giveDisinKey;
    KeyBind giveAmmoKey;

    KeyBindToggle autoSelfReviveToggleKey;
    KeyBind selfReviveKey;
    KeyBindToggle fullHpReviveToggleKey;

    // Full Bright Light Settings
    float fullBrightIntensity = 0.6f;
    ImVec4 fullBrightColor = {1.0f, 1.0f, 1.0f, 1.0f};

    void UpdateInput()
    {
        Config::HandleToggle(godmodeToggleKey, "player_godmode");
        Config::HandleToggle(infiAmmoToggleKey, "player_infinite_ammo");
        Config::HandleToggle(infiStaminaToggleKey, "player_infinite_stamina");
        Config::HandleToggle(glueInstantToggleKey, "player_gluegun_no_cooldown");
        Config::HandleToggle(instaHackToggleKey, "player_instant_hack");
        Config::HandleToggle(instantInteractToggleKey, "player_instant_interact");
        Config::HandleToggle(instantScanToggleKey, "player_instant_scan");
        Config::HandleToggle(soloScanToggleKey, "player_solo_scan");
        Config::HandleToggle(autoScanToggleKey, "player_auto_scan");
        Config::HandleToggle(showCodesToggleKey, "player_show_codes");
        Config::HandleToggle(fullAutoToggleKey, "player_full_auto");
        Config::HandleToggle(instantMeleeChargeToggleKey, "player_instant_melee_charge");
        Config::HandleToggle(noRecoilToggleKey, "player_no_recoil");
        Config::HandleToggle(noSpreadToggleKey, "player_no_spread");
        Config::HandleToggle(noShakeToggleKey, "player_no_shake");
        Config::HandleToggle(noFogToggleKey, "player_no_fog");
        Config::HandleToggle(fullBrightToggleKey, "player_full_bright");
        Config::HandleToggle(speedModToggleKey, "player_speed_modifier");
        Config::HandleToggle(forceWeakspotToggleKey, "player_force_weakspot");
        Config::HandleToggle(outgoingDamageToggleKey, "player_damage_enemy");
        Config::HandleToggle(localDamageToggleKey, "player_damage_received_self");
        Config::HandleToggle(teamDamageToggleKey, "player_damage_received_team");
        Config::HandleToggle(turretDamageToggleKey, "player_turret_damage");
        Config::HandleToggle(ToolStrength::glue.toggle, "player_glue_strength");
        Config::HandleToggle(ToolStrength::healing.toggle, "player_healing");
        Config::HandleToggle(ToolStrength::ammo.toggle, "player_ammo_packs");
        Config::HandleToggle(ToolStrength::mines.toggle, "player_mine_damage");
        Config::HandleToggle(ToolStrength::turretSpeed.toggle, "player_turret_speed");
        Config::HandleToggle(ToolStrength::regeneration.toggle, "player_regeneration");

        Config::HandleToggle(autoSelfReviveToggleKey, "player_auto_self_revive");
        Config::HandleToggle(fullHpReviveToggleKey, "player_full_hp_revive");

        if (giveHealthKey.isPressed())
            GiveLocalHealth();
        if (giveDisinKey.isPressed())
            GiveLocalDisinfection();
        if (giveAmmoKey.isPressed())
            GiveLocalAmmo();
        if (selfReviveKey.isPressed())
            SelfRevive();
    }

    void _GiveLocalHealth()
    {
        auto localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        if (!localPlayer)
            return;

        app::PlayerAgent_GiveHealth(localPlayer, localPlayer, 4.0f, nullptr);
    }

    void _GiveLocalDisinfection()
    {
        auto localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        if (!localPlayer)
            return;

        app::PlayerAgent_GiveDisinfection(localPlayer, localPlayer, 4.0f, nullptr);
    }

    void _GiveLocalAmmo()
    {
        auto localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        auto playerBackpack = app::PlayerBackpackManager_get_LocalBackpack(nullptr);
        if (!localPlayer || !playerBackpack)
            return;

        app::PlayerAgent_GiveAmmoRel(localPlayer, localPlayer, 4.0f, 4.0f, 4.0f, nullptr);
        app::PlayerAmmoStorage_UpdateAmmoInPack(playerBackpack->fields.AmmoStorage, app::AmmoType__Enum::ResourcePackRel, 99.0f, nullptr);
        app::PlayerAmmoStorage_UpdateAmmoInPack(playerBackpack->fields.AmmoStorage, app::AmmoType__Enum::CurrentConsumable, 99.0f, nullptr);
    }

    void GiveLocalHealth()
    {
        G::RunOnMainThread([] { _GiveLocalHealth(); });
    }

    void GiveLocalDisinfection()
    {
        G::RunOnMainThread([] { _GiveLocalDisinfection(); });
    }

    void GiveLocalAmmo()
    {
        G::RunOnMainThread([] { _GiveLocalAmmo(); });
    }

    void _SelfRevive()
    {
        auto localPlayer = app::PlayerManager_2_GetLocalPlayerAgent(nullptr);
        if (!localPlayer) return;
        app::Vector3 pos = localPlayer->fields._.m_position;
        app::AgentReplicatedActions_PlayerReviveAction(localPlayer, localPlayer, pos, nullptr);
    }

    void SelfRevive()
    {
        G::RunOnMainThread([] { _SelfRevive(); });
    }
}

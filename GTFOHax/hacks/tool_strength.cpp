#include "tool_strength.h"
#include "hooks.h"
#include "framework/helpers.h"

#include "MinHook.h"
#include <algorithm>

namespace ToolStrength
{
    Multiplier glue;
    Multiplier mines;
    Multiplier healing;
    Multiplier ammo;
    Multiplier regeneration;
    Multiplier turretSpeed;

    static float Factor(const Multiplier& multiplier)
    {
        return multiplier.toggle.isToggled() ? multiplier.value : 1.0f;
    }

    static float Factor(app::AgentModifier__Enum modifier)
    {
        switch (modifier)
        {
        case app::AgentModifier__Enum::GlueStrength: return Factor(glue);
        case app::AgentModifier__Enum::TripMineDamage: return Factor(mines);
        case app::AgentModifier__Enum::HealSupport: return Factor(healing);
        case app::AgentModifier__Enum::AmmoSupport: return Factor(ammo);
        case app::AgentModifier__Enum::RegenerationCap:
        case app::AgentModifier__Enum::RegenerationSpeed: return Factor(regeneration);
        default: return 1.0f;
        }
    }

    static bool IsLocalPlayer(const void* agent)
    {
        return agent && agent == G::localPlayer;
    }

    static float (*oApplyModifier)(app::Agent*, app::AgentModifier__Enum, float, MethodInfo*) = nullptr;
    static float hkApplyModifier(app::Agent* agent, app::AgentModifier__Enum modifier, float value, MethodInfo* method)
    {
        const float result = oApplyModifier(agent, modifier, value, method);
        const float factor = Factor(modifier);
        return factor != 1.0f && IsLocalPlayer(agent) ? result * factor : result;
    }

    // The game's modifier for the speed of turrets isn't used here, because it also makes them turn slower.
    // The host's game does the real shooting. On a client, this would only use up the ammo that it shows.
    static float TurretSpeed(const app::PlayerAgent* owner)
    {
        const bool isHost = (*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField;
        // Any number can be typed into a slider. 0 would stop the turret for good.
        return isHost && IsLocalPlayer(owner) ? (std::max)(Factor(turretSpeed), 0.1f) : 1.0f;
    }

    static float (*oGetSentryShotDelay)(app::ArchetypeDataBlock*, app::PlayerAgent*, bool, MethodInfo*) = nullptr;
    static float hkGetSentryShotDelay(app::ArchetypeDataBlock* data, app::PlayerAgent* owner, bool targetIsTagged, MethodInfo* method)
    {
        return oGetSentryShotDelay(data, owner, targetIsTagged, method) / TurretSpeed(owner);
    }

    // The pause between two bursts isn't part of the shot delay
    static void (*oUpdateFireBurst)(app::SentryGunInstance_Firing_Bullets*, bool, bool, MethodInfo*) = nullptr;
    static void hkUpdateFireBurst(app::SentryGunInstance_Firing_Bullets* firing, bool isMaster, bool targetIsTagged, MethodInfo* method)
    {
        const float oldTimer = firing->fields.m_burstTimer;
        oUpdateFireBurst(firing, isMaster, targetIsTagged, method);
        if (firing->fields.m_burstTimer == oldTimer || !firing->fields.m_core)
            return;
        const auto* turret = reinterpret_cast<app::SentryGunInstance*>(firing->fields.m_core);
        const float now = (*app::Clock__TypeInfo)->static_fields->_Time_k__BackingField;
        firing->fields.m_burstTimer = now + (firing->fields.m_burstTimer - now) / TurretSpeed(turret->fields._._._Owner_k__BackingField);
    }

    // app::X is only known once the game has loaded
    template <typename F>
    static void ForEachHook(F f)
    {
        f(app::AgentModifierManager_ApplyModifier, hkApplyModifier, oApplyModifier, "AgentModifierManager_ApplyModifier");
        f(app::ArchetypeDataBlock_GetSentryShotDelay, hkGetSentryShotDelay, oGetSentryShotDelay, "ArchetypeDataBlock_GetSentryShotDelay");
        f(app::SentryGunInstance_Firing_Bullets_UpdateFireBurst, hkUpdateFireBurst, oUpdateFireBurst, "SentryGunInstance_Firing_Bullets_UpdateFireBurst");
    }

    void AttachHooks()
    {
        ForEachHook([](auto target, auto* detour, auto& original, const char* name) {
            HookAttach(reinterpret_cast<PVOID>(target), reinterpret_cast<PVOID>(detour), reinterpret_cast<PVOID*>(&original), name);
        });
    }

    void UpdateHooks()
    {
        static bool enabled = true; // InitHooks enables everything
        bool wanted = false;
        for (const Multiplier* multiplier : { &glue, &mines, &healing, &ammo, &regeneration, &turretSpeed })
            wanted |= multiplier->toggle.isToggled();
        if (wanted == enabled)
            return;
        enabled = wanted;
        ForEachHook([wanted](auto target, auto*, auto&, const char*) {
            (wanted ? MH_QueueEnableHook : MH_QueueDisableHook)(reinterpret_cast<PVOID>(target));
        });
        // All at once, because every change stops the game's threads for a moment
        if (const MH_STATUS status = MH_ApplyQueued(); status != MH_OK)
            il2cppi_log_write(std::string("Switching the hooks for tools and packs failed: ") + MH_StatusToString(status));
    }
}

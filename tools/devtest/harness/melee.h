// The melee command: one attack, held for a given time, and what came out of it.
// Included by harness.cpp after features.h, which has the held input.
#pragma once

namespace
{
    struct MeleeTest
    {
        double start = 0, held = 0;
        float stamina = 0, fullTime = 0, power = 0;
        double fullAt = -1, warnedAt = -1, releasedAt = -1;
        int fullBlinks = 0, fullSounds = 0, warnBlinks = 0, warnSounds = 0;
        std::string states;
    } g_melee;

    bool IsCharging(app::eMeleeWeaponState__Enum state)
    {
        return state == app::eMeleeWeaponState__Enum::AttackChargeUpLeft || state == app::eMeleeWeaponState__Enum::AttackChargeUpRight;
    }

    const char* MeleeStateName(app::eMeleeWeaponState__Enum state)
    {
        static const char* names[] = { "None", "Idle", "Hitreact", "Light", "Light", "LightHit", "LightHit", "Charge", "Release",
            "Charge", "Release", "ReleaseHit", "ReleaseHit", "Push", "Cancel", "Cancel" };
        const auto i = static_cast<size_t>(state);
        return i < std::size(names) ? names[i] : "?";
    }

    app::MeleeWeaponFirstPerson* WieldedMelee(app::LocalPlayerAgent* player)
    {
        auto* item = player->fields._.Inventory->fields.m_wieldedItem;
        return ClassName(item) == "MeleeWeaponFirstPerson" ? reinterpret_cast<app::MeleeWeaponFirstPerson*>(item) : nullptr;
    }

    void (*oMeleeState)(app::MeleeWeaponFirstPerson*, app::eMeleeWeaponState__Enum, MethodInfo*);
    void hkMeleeState(app::MeleeWeaponFirstPerson* self, app::eMeleeWeaponState__Enum state, MethodInfo* method)
    {
        const auto old = self->fields._CurrentStateName_k__BackingField;
        if (g_melee.start)
        {
            char text[48];
            std::snprintf(text, sizeof(text), " %.3f:%s", Now() - g_melee.start, MeleeStateName(state));
            g_melee.states += text;
            if (IsCharging(old))
            {
                const auto* charge = reinterpret_cast<app::MWS_ChargeUp*>(self->fields.m_states->vector[static_cast<int>(old)]);
                const auto& data = app::ItemEquippable_get_MeleeArchetypeData(reinterpret_cast<app::ItemEquippable*>(self), nullptr)->fields;
                g_melee.releasedAt = Now() - g_melee.start;
                g_melee.fullTime = charge->fields.m_maxDamageTime;
                g_melee.power = (self->fields.m_damageToDeal - data._LightAttackDamage_k__BackingField)
                    / (data._ChargedAttackDamage_k__BackingField - data._LightAttackDamage_k__BackingField);
            }
        }
        oMeleeState(self, state, method);
    }

    void (*oChargeBlink)(app::CrosshairGuiLayer*, app::Color, MethodInfo*);
    void hkChargeBlink(app::CrosshairGuiLayer* self, app::Color color, MethodInfo* method)
    {
        if (g_melee.start)
        {
            const bool full = color.g > 0.9f; // white, the warning is red
            auto& at = full ? g_melee.fullAt : g_melee.warnedAt;
            at = at < 0 ? Now() - g_melee.start : at;
            (full ? g_melee.fullBlinks : g_melee.warnBlinks)++;
        }
        oChargeBlink(self, color, method);
    }

    uint32_t (*oPostSound)(app::CellSoundPlayer*, uint32_t, bool, MethodInfo*);
    uint32_t hkPostSound(app::CellSoundPlayer* self, uint32_t id, bool global, MethodInfo* method)
    {
        auto* player = g_melee.start ? LocalPlayer() : nullptr;
        if (auto* weapon = player ? WieldedMelee(player) : nullptr)
        {
            const auto& sounds = app::ItemEquippable_get_MeleeSFXData(reinterpret_cast<app::ItemEquippable*>(weapon), nullptr)->fields;
            g_melee.fullSounds += id == sounds._Charged_k__BackingField;
            g_melee.warnSounds += id == sounds._ChargedCancelWarning_k__BackingField;
        }
        return oPostSound(self, id, global, method);
    }

    // On the attacker's side, before the limb changes the damage
    void (*oMeleeDamage)(app::Dam_EnemyDamageLimb*, float, app::Agent*, app::Vector3, app::Vector3, float, float, float, float, float, bool,
        app::DamageNoiseLevel__Enum, uint32_t, MethodInfo*);
    void hkMeleeDamage(app::Dam_EnemyDamageLimb* limb, float damage, app::Agent* source, app::Vector3 pos, app::Vector3 dir, float stagger,
        float precision, float environment, float back, float sleeper, bool skipLimbs, app::DamageNoiseLevel__Enum noise, uint32_t gear,
        MethodInfo* method)
    {
        char text[200];
        std::snprintf(text, sizeof(text), "MELEE hit limb %d type %d damage %.3f stagger %.2f precision %.2f back %.2f sleeper %.2f",
            limb->fields.m_limbID, static_cast<int>(limb->fields.m_type), damage, stagger, precision, back, sleeper);
        Event(text);
        g_lastHit = limb->fields.m_base ? limb->fields.m_base->fields._Owner_k__BackingField : nullptr;
        oMeleeDamage(limb, damage, source, pos, dir, stagger, precision, environment, back, sleeper, skipLimbs, noise, gear, method);
    }

    // On the host, which decides about the health
    void (*oReceiveMelee)(app::Dam_EnemyDamageBase*, app::pFullDamageData, MethodInfo*);
    void hkReceiveMelee(app::Dam_EnemyDamageBase* self, app::pFullDamageData data, MethodInfo* method)
    {
        auto* owner = reinterpret_cast<app::Agent*>(self->fields._Owner_k__BackingField);
        const auto id = owner ? std::to_string(app::Agent_get_GlobalID(owner, nullptr)) : "?";
        const float before = self->fields._._Health_k__BackingField;
        oReceiveMelee(self, data, method);
        char text[120];
        std::snprintf(text, sizeof(text), "MELEE enemy %s health %.3f > %.3f", id.c_str(), before, self->fields._._Health_k__BackingField);
        Event(text);
    }

    void (*oLockDamage)(app::LG_WeakLockDamage*, float, bool, MethodInfo*);
    void hkLockDamage(app::LG_WeakLockDamage* self, float damage, bool open, MethodInfo* method)
    {
        oLockDamage(self, damage, open, method);
        char text[120];
        std::snprintf(text, sizeof(text), "MELEE lock damage %.3f health %.2f status %d", damage, self->fields._Health_k__BackingField,
            static_cast<int>(app::LG_WeakLock_get_Status(self->fields.m_lock, nullptr)));
        Event(text);
    }

    void (*oDoorDamage)(app::LG_WeakDoor*, app::eDoorDamageType__Enum, app::Vector3, app::Agent*, MethodInfo*);
    void hkDoorDamage(app::LG_WeakDoor* self, app::eDoorDamageType__Enum type, app::Vector3 pos, app::Agent* source, MethodInfo* method)
    {
        Event("MELEE door type " + std::to_string(static_cast<int>(type)));
        oDoorDamage(self, type, pos, source, method);
    }

    void MeleeInfo(app::MeleeWeaponFirstPerson* weapon)
    {
        auto* item = reinterpret_cast<app::ItemEquippable*>(weapon);
        const auto& anim = app::ItemEquippable_get_MeleeAnimationData(item, nullptr)->fields;
        const auto& data = app::ItemEquippable_get_MeleeArchetypeData(item, nullptr)->fields;
        char text[300];
        std::snprintf(text, sizeof(text), "melee %s hold=%.3f full=%.3f warning=%.3f auto=%.3f waits=%d light=%.3f charged=%.3f",
            Str(data._PublicName_k__BackingField).c_str(), anim._HoldToChargeTime_k__BackingField, anim._MaxDamageChargeTime_k__BackingField,
            anim._AutoAttackWarningTime_k__BackingField, anim._AutoAttackTime_k__BackingField, data._EvaluateHoldBeforeAttack_k__BackingField,
            data._LightAttackDamage_k__BackingField, data._ChargedAttackDamage_k__BackingField);
        Event(text);
    }

    void TickMelee()
    {
        if (!g_melee.start)
            return;
        auto* player = LocalPlayer();
        auto* weapon = player ? WieldedMelee(player) : nullptr;
        const double time = Now() - g_melee.start;
        const bool done = weapon && !g_melee.states.empty() && time > g_melee.held
            && weapon->fields._CurrentStateName_k__BackingField == app::eMeleeWeaponState__Enum::Idle;
        if (weapon && !done && time < g_melee.held + 10)
            return;

        char text[300];
        std::snprintf(text, sizeof(text), "swung held=%.3f stamina=%.2f fulltime=%.4f power=%.4f release=%.3f full=%.3f x%d sound x%d "
            "warning=%.3f x%d sound x%d |", g_melee.held, g_melee.stamina, g_melee.fullTime, g_melee.power, g_melee.releasedAt,
            g_melee.fullAt, g_melee.fullBlinks, g_melee.fullSounds, g_melee.warnedAt, g_melee.warnBlinks, g_melee.warnSounds);
        Event(text + g_melee.states);
        g_melee = {};
    }

    // Returns false if it isn't this command
    bool RunMeleeCommand(const std::string& cmd)
    {
        std::istringstream in(cmd);
        std::string op, what;
        in >> op >> what;
        if (op != "melee")
            return false;
        auto* player = LocalPlayer();
        auto* weapon = player ? WieldedMelee(player) : nullptr;
        if (!weapon)
            Event("melee FAILED, there is no melee weapon in hand");
        else if (what == "info")
            MeleeInfo(weapon);
        else
        {
            float stamina = 1;
            in >> stamina;
            player->fields._.Stamina->fields.m_currentStamina = stamina;
            g_melee = {};
            g_melee.start = Now();
            g_melee.held = std::atof(what.c_str());
            g_melee.stamina = stamina;
            Hold(static_cast<int>(app::InputAction__Enum::Fire), g_melee.held, 1);
        }
        return true;
    }

    bool InstallMeleeHooks()
    {
        return Hook(app::MeleeWeaponFirstPerson_ChangeState, &hkMeleeState, &oMeleeState)
            && Hook(app::CrosshairGuiLayer_TriggerChargeUpBlink, &hkChargeBlink, &oChargeBlink)
            && Hook(app::CellSoundPlayer_Post_2, &hkPostSound, &oPostSound)
            && Hook(app::Dam_EnemyDamageLimb_MeleeDamage, &hkMeleeDamage, &oMeleeDamage)
            && Hook(app::Dam_EnemyDamageBase_ReceiveMeleeDamage, &hkReceiveMelee, &oReceiveMelee)
            && Hook(app::LG_WeakLockDamage_ProcessIncomingDamage, &hkLockDamage, &oLockDamage)
            && Hook(app::LG_WeakDoor_AttemptDamage, &hkDoorDamage, &oDoorDamage);
    }
}

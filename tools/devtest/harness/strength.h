// Commands that measure what tools and packs do, in numbers. Part of harness.cpp.

namespace
{
    // ---- Real boosters, only in this game's memory

    void Booster(int playerIndex, int modifier, float value)
    {
        static std::map<std::pair<int, int>, uint32_t> active;
        auto* players = (*app::PlayerManager_2__TypeInfo)->static_fields->PlayerAgentsInLevel;
        if (!players || playerIndex < 0 || playerIndex >= players->fields._size)
            return Event("booster FAILED, there is no such player");
        auto* agent = reinterpret_cast<app::Agent*>(players->fields._items->vector[playerIndex]);
        const auto type = static_cast<app::AgentModifier__Enum>(modifier);
        const std::pair key(playerIndex, modifier);
        if (active.contains(key))
            app::AgentModifierManager_ClearModifierChange(active[key], nullptr);
        active.erase(key);
        if (value != 0)
            active[key] = app::AgentModifierManager_AddModifierValue(agent, type, value, 0, nullptr);
        Event("booster " + std::to_string(modifier) + " of player " + std::to_string(playerIndex) + " is "
            + std::to_string(app::AgentModifierManager_GetModifierValue(agent, type, nullptr)));
    }

    // ---- Measuring: prints every change of health, ammo, foam and turret fire

    struct TurretFire
    {
        int shots = 0;
        double first = 0, last = 0;
    };

    struct EnemyState
    {
        float health, foam;
        bool frozen;
        double frozenSince;
    };

    struct Measurement
    {
        double start = 0, end = 0;
        std::map<std::string, float> values;
        std::map<unsigned, EnemyState> enemies;
        std::map<std::string, TurretFire> turrets;
    } g_measure;

    void MeasureEvent(const std::string& text)
    {
        char time[24];
        std::snprintf(time, sizeof(time), "measure %.2f ", Now() - g_measure.start);
        Event(time + text);
    }

    void MeasureValue(const std::string& name, float value)
    {
        const auto [it, isNew] = g_measure.values.try_emplace(name, value);
        if (!isNew && std::abs(it->second - value) > 0.001f)
            MeasureEvent(name + " " + std::to_string(it->second) + " -> " + std::to_string(value));
        it->second = value;
    }

    const char* OwnerName(const app::PlayerAgent* owner)
    {
        return !owner ? "nobody" : owner == reinterpret_cast<app::PlayerAgent*>(LocalPlayer()) ? "me" : "other";
    }

    // Called once for every shot of a turret, also in the games that only show it
    void (*oTurretAmmo)(app::SentryGunInstance_Firing_Bullets*, int32_t, MethodInfo*);
    void hkTurretAmmo(app::SentryGunInstance_Firing_Bullets* self, int32_t bullets, MethodInfo* method)
    {
        if (g_measure.end != 0 && self->fields.m_core)
        {
            auto* turret = reinterpret_cast<app::SentryGunInstance*>(self->fields.m_core);
            auto& fire = g_measure.turrets[std::string(OwnerName(turret->fields._._._Owner_k__BackingField)) + " mode "
                + std::to_string(static_cast<int>(self->fields.m_fireMode))];
            if (fire.shots++ == 0)
                fire.first = Now();
            fire.last = Now();
        }
        oTurretAmmo(self, bullets, method);
    }

    void MeasureEnemies(app::LocalPlayerAgent* player)
    {
        for (auto* enemy : EnemiesWithin(player, 60))
        {
            const unsigned id = app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(enemy), nullptr);
            const auto& damage = enemy->fields.Damage->fields;
            const float health = damage._._Health_k__BackingField, foam = damage.m_attachedGlueVolume;
            const bool frozen = damage._IsStuckInGlue_k__BackingField;
            const auto [it, isNew] = g_measure.enemies.try_emplace(id, EnemyState{ health, foam, frozen, 0 });
            auto& old = it->second;
            const std::string name = "enemy " + std::to_string(id);
            if (old.health != health)
                MeasureEvent(name + " health " + std::to_string(old.health) + " -> " + std::to_string(health));
            if (foam > old.foam)
                MeasureEvent(name + " foam " + std::to_string(old.foam) + " -> " + std::to_string(foam) + " of "
                    + std::to_string(enemy->fields.EnemyBalancingData->fields._GlueTolerance_k__BackingField));
            if (frozen && !old.frozen)
            {
                old.frozenSince = Now();
                MeasureEvent(name + " is frozen");
            }
            if (!frozen && old.frozen)
                MeasureEvent(name + " is free after " + std::to_string(Now() - old.frozenSince) + " s");
            old.health = health;
            old.foam = foam;
            old.frozen = frozen;
        }
    }

    void TickMeasure()
    {
        if (g_measure.end == 0)
            return;
        auto* player = LocalPlayer();
        if (!player)
        {
            g_measure.end = 0;
            return Event("measure ended, the player is gone");
        }
        auto* players = (*app::PlayerManager_2__TypeInfo)->static_fields->PlayerAgentsInLevel;
        for (int i = 0; players && i < players->fields._size; i++)
        {
            auto* agent = players->fields._items->vector[i];
            if (agent && agent->fields.Damage)
                MeasureValue(std::string(OwnerName(agent)) + " " + std::to_string(i) + " health", agent->fields.Damage->fields._._Health_k__BackingField);
        }
        if (const auto* ammo = Ammo())
        {
            MeasureValue("ammo main", ammo->StandardAmmo->fields.AmmoInPack);
            MeasureValue("ammo special", ammo->SpecialAmmo->fields.AmmoInPack);
            MeasureValue("ammo tool", ammo->ClassAmmo->fields.AmmoInPack);
            MeasureValue("ammo pack", ammo->ResourcePackAmmo->fields.AmmoInPack);
        }
        MeasureEnemies(player);
        if (Now() < g_measure.end)
            return;
        for (const auto& [name, fire] : g_measure.turrets)
        {
            const double seconds = fire.last - fire.first;
            MeasureEvent("turret of " + name + " fired " + std::to_string(fire.shots) + " in " + std::to_string(seconds) + " s, "
                + std::to_string(seconds > 0 ? (fire.shots - 1) / seconds : 0) + " per second");
        }
        MeasureEvent("end");
        g_measure.end = 0;
    }

    // What the game's data says, and the range of every fog repeller
    void ToolData(app::LocalPlayerAgent* player)
    {
        char text[200];
        const auto& data = player->fields._.PlayerData->fields;
        std::snprintf(text, sizeof(text), "tooldata regeneration to %g, %g per second, every %g s, %g s after damage",
            data._healthRegenRelMax_k__BackingField, data._healthRegenPerSecond_k__BackingField, data._healthRegenDelay_k__BackingField,
            data._healthRegenStartDelayAfterDamage_k__BackingField);
        Event(text);
        if (const auto* ammo = Ammo())
        {
            std::snprintf(text, sizeof(text), "tooldata ammo max %g %g %g", ammo->StandardAmmo->fields.AmmoMaxCap,
                ammo->SpecialAmmo->fields.AmmoMaxCap, ammo->ClassAmmo->fields.AmmoMaxCap);
            Event(text);
        }
        for (auto* repeller : FindObjects<app::FogRepellerInstance>("", "FogRepellerInstance"))
        {
            const auto& sphere = repeller->fields.m_repellerSphere->fields;
            std::snprintf(text, sizeof(text), "tooldata fog repeller of %s, range %g, now %g", OwnerName(repeller->fields._._Owner_k__BackingField),
                sphere._Range_k__BackingField, sphere.m_currentRange);
            Event(text);
        }
        for (auto* mine : FindObjects<app::MineDeployerInstance_Detonate_Explosive>("", "MineDeployerInstance_Detonate_Explosive"))
        {
            const auto& data = mine->fields;
            std::snprintf(text, sizeof(text), "tooldata mine, damage %g at %g m to %g at %g m, radius %g",
                data.m_damageMax, data.m_distanceMin, data.m_damageMin, data.m_distanceMax, data.m_radius);
            Event(text);
        }
        for (auto* turret : FindObjects<app::SentryGunInstance>("", "SentryGunInstance"))
        {
            auto* block = turret->fields._._ArchetypeData_k__BackingField;
            if (!block)
                continue;
            const auto& gun = block->fields;
            std::snprintf(text, sizeof(text), "tooldata turret of %s, mode %d, shot delay %g, burst %d every %g s, turns %g, ammo %g",
                OwnerName(turret->fields._._._Owner_k__BackingField), static_cast<int>(gun._FireMode_k__BackingField), gun._ShotDelay_k__BackingField,
                gun._BurstShotCount_k__BackingField, gun._BurstDelay_k__BackingField, gun._Sentry_RotationSpeed_k__BackingField, turret->fields.m_ammo);
            Event(text);
        }
    }

    // Sets off every mine, wherever they are
    void Detonate(app::LocalPlayerAgent* player)
    {
        for (auto* mine : FindObjects<app::MineDeployerInstance>("", "MineDeployerInstance"))
        {
            Event(std::string("detonating a mine of ") + OwnerName(mine->fields._._._Owner_k__BackingField) + " at "
                + ToText(PositionOf(mine)));
            app::MineDeployerInstance_WantItemAction(mine, reinterpret_cast<app::PlayerAgent*>(player),
                app::SyncedItemAction_New__Enum::Trigger, nullptr);
        }
    }

    // Returns false if it isn't one of these commands
    bool RunStrengthCommand(const std::string& cmd)
    {
        std::istringstream in(cmd);
        std::string op;
        in >> op;
        if (op != "booster" && op != "measure" && op != "tooldata" && op != "detonate" && op != "setammo" && op != "stopbots")
            return false;
        auto* player = LocalPlayer();
        if (!player)
            Event(op + " FAILED, there is no player yet");
        else if (op == "booster")
        {
            int index = 0, modifier = 0;
            float value = 0;
            in >> index >> modifier >> value;
            Booster(index, modifier, value);
        }
        else if (op == "measure")
        {
            double seconds = 10;
            in >> seconds;
            g_measure = {};
            g_measure.start = Now();
            g_measure.end = Now() + seconds;
        }
        else if (op == "detonate")
            Detonate(player);
        else if (op == "stopbots")
            app::PlayerManager_2_DisableBotAI((*app::PlayerManager_2__TypeInfo)->static_fields->Current, nullptr);
        else if (op == "setammo")
        {
            float amount = 0;
            in >> amount;
            auto* storage = app::PlayerBackpackManager_get_LocalBackpack(nullptr)->fields.AmmoStorage;
            for (auto type : { app::AmmoType__Enum::Standard, app::AmmoType__Enum::Special, app::AmmoType__Enum::Class })
                app::PlayerAmmoStorage_SetAmmo(storage, type, amount, nullptr);
        }
        else
            ToolData(player);
        return true;
    }

    bool InstallStrengthHooks()
    {
        return Hook(app::SentryGunInstance_Firing_Bullets_UpdateAmmo, &hkTurretAmmo, &oTurretAmmo);
    }
}

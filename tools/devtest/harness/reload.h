// The refill and tags commands: how long a weapon or the bio tracker makes the player wait, and what happens to the ammo.
// Included by harness.cpp after features.h, which has the held input.
#pragma once

namespace
{
    void Release(app::InputAction__Enum action)
    {
        for (auto& held : g_held)
            if (held.action == action)
                held.end = 0;
    }

    // ---- refill: one reload

    struct RefillTest
    {
        bool pressed = false;
        double giveUp = 0, end = 0, pressedAt = 0;
        app::BulletWeapon* gun = nullptr;
        app::InventorySlotAmmo* ammo = nullptr;
        int clip = 0, pack = 0; // as asked for
        int pressFrame = 0;
        int clip0 = 0, pack0 = 0, clip1 = 0, pack1 = 0;
        double filledAt = -1, readyAt = -1, shotAt = -1;
        int filledFrames = -1, shotFrames = -1;
        float lastFire = 0;
        bool wasReloading = false;
        int steps = 0;
        bool byTrigger = false; // with the game's auto reload, instead of the reload key
        bool autoReload = false;
        double nextPull = 0;
        int action = 0; // pressed after the reload key, instead of the trigger
        double actionDelay = 0, actionSeconds = 0;
        bool actionDone = false;
    } g_refill;

    std::map<void*, bool> g_magazineShown;
    void (*oMagazineVisible)(app::BulletWeapon*, bool, MethodInfo*);
    void hkMagazineVisible(app::BulletWeapon* self, bool value, MethodInfo* method)
    {
        g_magazineShown[self] = value;
        oMagazineVisible(self, value, method);
    }

    // The steps of reloads and shots, as the player who does them and as everybody else sees and hears them
    void (*oAnimationStep)(app::ItemEquippable*, app::WeaponAnimSequenceItem*, float, MethodInfo*);
    void hkAnimationStep(app::ItemEquippable* self, app::WeaponAnimSequenceItem* item, float speed, MethodInfo* method)
    {
        if (g_refill.gun == reinterpret_cast<app::BulletWeapon*>(self))
            g_refill.steps++;
        auto* owner = self->fields._._Owner_k__BackingField;
        if (g_watch.end && item && owner)
        {
            static const char* types[] = { "weapon", "front", "lefthand", "magazine hand", "receiver", "sound", "ammo", "empty", "stock",
                "righthand", "magazine", "casing" };
            const auto type = static_cast<size_t>(item->fields._Type_k__BackingField);
            WatchEvent("player" + std::to_string(app::PlayerAgent_get_PlayerSlotIndex(owner, nullptr)) + " step "
                + (type < std::size(types) ? types[type] : "?") + " " + Str(item->fields._StringData_k__BackingField));
        }
        oAnimationStep(self, item, speed, method);
    }

    int BulletsIn(const app::InventorySlotAmmo* ammo)
    {
        return static_cast<int>(std::floor(ammo->fields.AmmoInPack / ammo->fields.CostOfBullet + 0.01f));
    }

    std::string Magazine(app::BulletWeapon* gun)
    {
        int shown = 0;
        auto* bullets = gun->fields.m_magazineCartridges;
        for (int i = 0; bullets && i < bullets->fields._size; i++)
            shown += app::GameObject_get_activeSelf(app::Component_1_get_gameObject(
                reinterpret_cast<app::Component_1*>(bullets->fields._items->vector[i]), nullptr), nullptr);
        const auto it = g_magazineShown.find(gun);
        return std::string(it == g_magazineShown.end() ? "untouched" : it->second ? "shown" : "hidden") + " bullets "
            + std::to_string(shown) + "/" + std::to_string(bullets ? bullets->fields._size : 0);
    }

    bool& AutoReload() { return (*app::CellSettingsManager__TypeInfo)->static_fields->SettingsData->fields._Gameplay_k__BackingField->fields.AutoReload->fields.m_value; }

    void StartRefill(app::LocalPlayerAgent* player, std::istringstream& in)
    {
        g_refill = {};
        std::string key;
        in >> g_refill.clip >> g_refill.pack >> key >> g_refill.action >> g_refill.actionDelay >> g_refill.actionSeconds;
        g_refill.byTrigger = key == "trigger";
        g_refill.giveUp = Now() + 6;
        if (Clip(player) < 0)
        {
            g_refill = {};
            return Event("refilled FAILED, there is no gun in hand");
        }
        g_refill.gun = reinterpret_cast<app::BulletWeapon*>(player->fields._.Inventory->fields.m_wieldedItem);
    }

    void EndRefill(app::LocalPlayerAgent* player)
    {
        if (g_refill.byTrigger)
            AutoReload() = g_refill.autoReload;
        const auto& r = g_refill;
        auto* gun = r.gun;
        char line[500];
        std::snprintf(line, sizeof(line), "refilled mode=%d size=%d time=%.2f charge=%.2f clip=%d,%d,%d pack=%d,%d,%d filled=%.1f/%d "
            "shot=%.1f/%d reloading=%d steps=%d state=%d outofammo=%d magazine=%s | %s",
            static_cast<int>(gun->fields._._._ArchetypeData_k__BackingField->fields._FireMode_k__BackingField),
            app::BulletWeapon_GetMaxClip(gun, nullptr), app::BulletWeapon_get_ReloadTime(gun, nullptr),
            gun->fields._._._ArchetypeData_k__BackingField->fields._SpecialChargetupTime_k__BackingField,
            r.clip0, r.clip1, gun->fields.m_clip, r.pack0, r.pack1, BulletsIn(r.ammo), r.filledAt, r.filledFrames, r.shotAt, r.shotFrames,
            r.wasReloading, r.steps, static_cast<int>(player->fields._.Locomotion->fields.m_currentStateEnum), gun->fields._.m_wasOutOfAmmo,
            Magazine(gun).c_str(), Str(app::ItemEquippable_get_PublicName(reinterpret_cast<app::ItemEquippable*>(gun), nullptr)).c_str());
        g_refill = {};
        Event(line);
    }

    void TickRefill()
    {
        auto& r = g_refill;
        if (!r.gun)
            return;
        auto* player = LocalPlayer();
        if (!player || Now() > r.giveUp)
        {
            if (r.pressed && r.byTrigger)
                AutoReload() = r.autoReload;
            g_refill = {};
            Release(app::InputAction__Enum::Fire);
            return Event(player ? "refilled FAILED, the gun never got ready" : "refilled FAILED, the player is gone");
        }
        auto* gun = r.gun;
        const auto* trigger = gun->fields.m_archeType;
        const bool inHand = reinterpret_cast<app::BulletWeapon*>(player->fields._.Inventory->fields.m_wieldedItem) == gun;
        const bool busy = app::FirstPersonItemHolder_get_ItemIsBusy(player->fields.m_FPItemHolder, nullptr);
        const float time = app::Time_get_time(nullptr);
        const bool ready = inHand && !busy && !trigger->fields.m_firing && time > trigger->fields.m_nextShotTimer
            && time > trigger->fields.m_nextBurstTimer;
        const int frame = app::Time_get_frameCount(nullptr);
        if (!r.pressed)
        {
            if (!ready || !g_held.empty())
                return;
            auto* storage = app::PlayerBackpackManager_get_LocalBackpack(nullptr)->fields.AmmoStorage;
            r.ammo = app::PlayerAmmoStorage_GetInventorySlotAmmo_1(storage, app::BulletWeapon_get_AmmoType(gun, nullptr), nullptr);
            const int size = app::BulletWeapon_GetMaxClip(gun, nullptr);
            r.clip0 = r.clip < 0 ? size / 2 : r.clip;
            r.pack0 = r.pack < 0 ? size * 3 : r.pack;
            app::BulletWeapon_SetCurrentClip(gun, r.clip0, nullptr);
            r.ammo->fields.AmmoInPack = (r.pack0 + 0.001f) * r.ammo->fields.CostOfBullet;
            storage->fields.NeedsSync = true;
            r.lastFire = gun->fields.m_lastFireTime;
            r.pressed = true;
            r.pressFrame = frame + 1;
            r.giveUp = Now() + 10;
            if (r.byTrigger)
            {
                r.autoReload = AutoReload();
                AutoReload() = true;
            }
            else
                Hold(static_cast<int>(app::InputAction__Enum::Reload), 0.05, 1);
            return;
        }
        if (frame <= r.pressFrame)
            return;

        // The first pull only clicks, the second one reloads
        if (r.byTrigger && r.shotAt < 0 && Now() >= r.nextPull)
        {
            r.nextPull = Now() + 0.3;
            Hold(static_cast<int>(app::InputAction__Enum::Fire), 0.15, 1);
        }

        // Pulling the trigger counts as a press too. With auto reload, the pull that reloads is the one that counts.
        if (!r.pressedAt || (r.byTrigger && r.filledAt < 0 && !busy))
            r.pressedAt = g_pressTime;
        const double since = (Now() - r.pressedAt) * 1000;
        r.wasReloading |= gun->fields._._._IsReloading_k__BackingField;
        if (r.filledAt < 0 && gun->fields.m_clip > r.clip0)
        {
            r.filledAt = since;
            r.filledFrames = frame - r.pressFrame;
            r.clip1 = gun->fields.m_clip;
            r.pack1 = BulletsIn(r.ammo);
        }
        if (r.action)
        {
            if (!r.actionDone && since >= r.actionDelay * 1000)
            {
                r.actionDone = true;
                Hold(r.action, r.actionSeconds, 1);
                if (r.action == static_cast<int>(app::InputAction__Enum::Run))
                    Hold(static_cast<int>(app::InputAction__Enum::MoveVertical), r.actionSeconds, 1);
                r.end = Now() + (std::max)(app::BulletWeapon_get_ReloadTime(gun, nullptr) + 1.0, r.actionSeconds + 0.5);
            }
        }
        else if (r.shotAt < 0)
        {
            if (gun->fields.m_lastFireTime != r.lastFire)
            {
                r.shotAt = since;
                r.shotFrames = frame - r.pressFrame;
                r.end = Now() + 0.3;
                Release(app::InputAction__Enum::Fire);
            }
            else if (!r.byTrigger && ready && gun->fields.m_clip > 0 && !FindHeld(app::InputAction__Enum::Fire, app::eFocusState__Enum::None))
                Hold(static_cast<int>(app::InputAction__Enum::Fire), 9, 1);
        }
        if (r.end && Now() >= r.end)
            EndRefill(player);
    }

    // ---- tags: the bio tracker, as fast as it goes

    struct TagTest
    {
        double start = 0, end = 0;
        bool wasTagging = false, wasRecharging = false;
        int pressFrame = 0;
        std::string log;
    } g_tags;

    void (*oTagged)(app::EnemyAgent*, MethodInfo*);
    void hkTagged(app::EnemyAgent* self, MethodInfo* method)
    {
        if (g_watch.end)
            WatchEvent("tagged " + std::to_string(app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(self), nullptr)));
        oTagged(self, method);
    }

    void TickTags()
    {
        auto& t = g_tags;
        if (!t.start)
            return;
        auto* player = LocalPlayer();
        auto* item = player ? player->fields._.Inventory->fields.m_wieldedItem : nullptr;
        if (ClassName(item) != "EnemyScanner" || Now() >= t.end)
        {
            Release(app::InputAction__Enum::Fire);
            Event(ClassName(item) != "EnemyScanner" ? "tags FAILED, there is no bio tracker in hand" : "tags done" + t.log);
            t = {};
            return;
        }
        const auto& tracker = reinterpret_cast<app::EnemyScanner*>(item)->fields;
        char text[120];
        if (tracker.m_tagging != t.wasTagging || tracker.m_recharging != t.wasRecharging)
        {
            const bool tagged = t.wasTagging && !tracker.m_tagging && tracker.m_recharging;
            std::snprintf(text, sizeof(text), " %.3f:%s", Now() - t.start, tagged
                ? ("tagged" + std::to_string(tracker.m_taggableEnemies ? tracker.m_taggableEnemies->fields._size : 0)).c_str()
                : tracker.m_tagging ? "charging" : tracker.m_recharging ? "cooldown" : t.wasTagging ? "aborted" : "ready");
            t.log += text;
        }
        t.wasTagging = tracker.m_tagging;
        t.wasRecharging = tracker.m_recharging;

        const int frame = app::Time_get_frameCount(nullptr);
        const bool held = FindHeld(app::InputAction__Enum::Fire, app::eFocusState__Enum::None);
        if (!held && !tracker.m_recharging)
        {
            auto enemies = EnemiesWithin(player, 60);
            SortByDistance(player, enemies);
            if (!enemies.empty())
                LookAt(player, enemies.front()->fields._.m_position);
            Hold(static_cast<int>(app::InputAction__Enum::Fire), 9, 1);
            t.pressFrame = frame + 1;
        }
        else if (held && !tracker.m_tagging && frame > t.pressFrame + 1)
            Release(app::InputAction__Enum::Fire); // it has tagged, or found nobody
    }

    // Returns false if it isn't one of these commands
    bool RunReloadCommand(const std::string& cmd)
    {
        std::istringstream in(cmd);
        std::string op;
        in >> op;
        if (op != "refill" && op != "tags")
            return false;
        auto* player = LocalPlayer();
        if (!player)
            Event(op + " FAILED, there is no player yet");
        else if (op == "refill")
            StartRefill(player, in);
        else
        {
            double seconds = 10;
            in >> seconds;
            g_tags = { Now(), Now() + seconds };
        }
        return true;
    }

    bool InstallReloadHooks()
    {
        return Hook(app::BulletWeapon_SetMagazineVisibile, &hkMagazineVisible, &oMagazineVisible)
            && Hook(app::ItemEquippable_PerformWeaponAnimationAction, &hkAnimationStep, &oAnimationStep)
            && Hook(app::EnemyAgent_SyncPlaceNavMarkerTag, &hkTagged, &oTagged);
    }
}

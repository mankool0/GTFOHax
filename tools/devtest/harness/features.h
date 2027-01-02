// Commands that use the game like a player does, and write down what really happens. They are for testing the
// features of the mod: run the same command with a feature off and on, and compare the results.
// Included by harness.cpp, which has the functions for the events and the local player.
#pragma once

namespace
{
    // ---- Input: hold down a key of the game, without the keyboard

    struct HeldInput
    {
        app::InputAction__Enum action;
        float value;
        double end;
        int firstFrame, lastFrame; // the last one is set when the time is over
    };
    std::vector<HeldInput> g_held;

    const HeldInput* FindHeld(app::InputAction__Enum action, app::eFocusState__Enum filter)
    {
        if (g_held.empty() || (filter != app::eFocusState__Enum::None && filter != app::FocusStateManager_get_CurrentState(nullptr)))
            return nullptr;
        for (const auto& held : g_held)
            if (held.action == action)
                return &held;
        return nullptr;
    }

    using ButtonFunc = bool (*)(app::InputAction__Enum, app::eFocusState__Enum, MethodInfo*);
    using AxisFunc = float (*)(app::InputAction__Enum, app::eFocusState__Enum, MethodInfo*);
    ButtonFunc oButton[2], oButtonDown[2], oButtonUp[2]; // with and without a gamepad
    AxisFunc oAxis[2];

    template <int N>
    bool hkButton(app::InputAction__Enum action, app::eFocusState__Enum filter, MethodInfo* method)
    {
        const auto* held = FindHeld(action, filter);
        return (held && !held->lastFrame) || oButton[N](action, filter, method);
    }

    int g_pressFrame = 0;
    double g_pressTime = 0; // when the game first saw the last press of hold or tap

    template <int N>
    bool hkButtonDown(app::InputAction__Enum action, app::eFocusState__Enum filter, MethodInfo* method)
    {
        const auto* held = FindHeld(action, filter);
        if (!held || held->firstFrame != app::Time_get_frameCount(nullptr))
            return oButtonDown[N](action, filter, method);
        if (g_pressFrame != held->firstFrame)
        {
            g_pressFrame = held->firstFrame;
            g_pressTime = Now();
        }
        return true;
    }

    template <int N>
    bool hkButtonUp(app::InputAction__Enum action, app::eFocusState__Enum filter, MethodInfo* method)
    {
        const auto* held = FindHeld(action, filter);
        return (held && held->lastFrame == app::Time_get_frameCount(nullptr)) || oButtonUp[N](action, filter, method);
    }

    template <int N>
    float hkAxis(app::InputAction__Enum action, app::eFocusState__Enum filter, MethodInfo* method)
    {
        const auto* held = FindHeld(action, filter);
        return held && !held->lastFrame ? held->value : oAxis[N](action, filter, method);
    }

    void Hold(int action, double seconds, float value)
    {
        g_held.push_back({ static_cast<app::InputAction__Enum>(action), value, Now() + seconds,
            app::Time_get_frameCount(nullptr) + 1, 0 });
    }

    // Any number of: ACTION SECONDS VALUE. A single one works without the value.
    void HoldAll(std::istringstream& in)
    {
        int action = 0;
        double seconds = 0;
        while (in >> action >> seconds)
        {
            float value = 1;
            in >> value;
            Hold(action, seconds, value);
        }
    }

    struct Taps
    {
        int action = 0, left = 0;
        double gap = 0, next = 0;
    } g_taps;

    void TickHeld()
    {
        if (g_taps.left > 0 && Now() >= g_taps.next)
        {
            Hold(g_taps.action, g_taps.gap / 2, 1);
            g_taps.left--;
            g_taps.next = Now() + g_taps.gap;
        }
        const int frame = app::Time_get_frameCount(nullptr);
        std::erase_if(g_held, [&](const HeldInput& held) { return held.lastFrame && frame > held.lastFrame; });
        for (auto& held : g_held)
            if (!held.lastFrame && Now() >= held.end)
                held.lastFrame = frame + 1;
    }

    // ---- Recording: what the game does while an input is held

    struct Ray
    {
        const char* from; // own, or other for bots, sentries, glue guns and the weapons of others
        app::Vector3 origin, dir, hit;
        float spread, angX, angY;
        bool hitsSomething;
    };

    struct Recording
    {
        double start = 0, end = 0;
        std::vector<Ray> rays;
        int glueShots = 0, glueBursts = 0, hitReacts = 0, shakes = 0;
        float maxSpeed = 0, maxHeight = 0;
        app::Vector3 startPos{}, startDir{}, kickDir{};
        float maxKick = 0;
        int startClip = 0;
        float startPack = 0;
        float startStamina = 0, minStamina = 1;
        double chargeStart = 0;
        float charge = 0, swingDamage = 0; // seconds until the first full charge, and the damage of the last charged swing
    } g_rec;

    bool IsRecording() { return g_rec.end != 0; }

    float AngleBetween(const app::Vector3& a, const app::Vector3& b)
    {
        const float dot = a.x * b.x + a.y * b.y + a.z * b.z;
        const float len = std::sqrt((a.x * a.x + a.y * a.y + a.z * a.z) * (b.x * b.x + b.y * b.y + b.z * b.z));
        return len > 0 ? std::acos(std::clamp(dot / len, -1.0f, 1.0f)) / kDegToRad : 0;
    }

    // The mod hooks these too, and calls us after its own changes
    void RecordRay(const char* from, app::Weapon_WeaponHitData* data, const app::Vector3& origin, bool hit)
    {
        if (!IsRecording() || !data)
            return;
        const auto& f = data->fields;
        g_rec.rays.push_back({ from, origin, f.fireDir, f.rayHit.m_Point, f.randomSpread, f.angOffsetX, f.angOffsetY, hit });
    }

    bool (*oCastRay)(app::Transform*, app::Weapon_WeaponHitData**, int32_t, MethodInfo*);
    bool hkCastRay(app::Transform* muzzle, app::Weapon_WeaponHitData** data, int32_t mask, MethodInfo* method)
    {
        const float spread = data && *data ? (*data)->fields.randomSpread : 0;
        const bool hit = oCastRay(muzzle, data, mask, method);
        if (data && *data)
        {
            RecordRay("other", *data, app::Transform_get_position(muzzle, nullptr), hit);
            if (IsRecording())
                g_rec.rays.back().spread = spread;
        }
        return hit;
    }

    bool (*oCastRay1)(app::Transform*, app::Weapon_WeaponHitData**, app::Vector3, int32_t, MethodInfo*);
    bool hkCastRay1(app::Transform* align, app::Weapon_WeaponHitData** data, app::Vector3 origin, int32_t mask, MethodInfo* method)
    {
        const bool hit = oCastRay1(align, data, origin, mask, method);
        if (data && IsRecording())
        {
            // Magic Bullet moves the origin, but not what the weapon is aligned to
            auto* player = LocalPlayer();
            const auto at = app::Transform_get_position(align, nullptr);
            const auto eye = player ? player->fields._.m_eyePosition : app::Vector3{};
            const bool own = (at.x - eye.x) * (at.x - eye.x) + (at.y - eye.y) * (at.y - eye.y) + (at.z - eye.z) * (at.z - eye.z) < 0.5f;
            RecordRay(own ? "own" : "other", *data, origin, hit);
        }
        return hit;
    }

    void (*oGlueSingle)(app::GlueGun*, float, bool, MethodInfo*);
    void hkGlueSingle(app::GlueGun* self, float pressure, bool sound, MethodInfo* method)
    {
        g_rec.glueShots++;
        oGlueSingle(self, pressure, sound, method);
    }

    void (*oGlueBurst)(app::GlueGun*, float, MethodInfo*);
    void hkGlueBurst(app::GlueGun* self, float pressure, MethodInfo* method)
    {
        g_rec.glueBursts++;
        oGlueBurst(self, pressure, method);
    }

    void (*oHitreact)(app::Dam_PlayerDamageLocal*, float, app::Vector3, bool, bool, bool, MethodInfo*);
    void hkHitreact(app::Dam_PlayerDamageLocal* self, float damage, app::Vector3 dir, bool shake, bool dialog, bool push, MethodInfo* method)
    {
        g_rec.hitReacts++;
        g_rec.shakes += shake;
        oHitreact(self, damage, dir, shake, dialog, push, method);
    }

    std::string ClassName(void* object)
    {
        return object ? il2cpp_class_get_name(il2cpp_object_get_class(static_cast<Il2CppObject*>(object))) : "nothing";
    }

    // Bullets in the magazine, or -1
    int Clip(app::LocalPlayerAgent* player)
    {
        auto* item = player->fields._.Inventory->fields.m_wieldedItem;
        const auto name = ClassName(item);
        return name == "BulletWeapon" || name == "Shotgun" ? reinterpret_cast<app::BulletWeapon*>(item)->fields.m_clip : -1;
    }

    app::PlayerAmmoStorage__Fields* Ammo()
    {
        auto* backpack = app::PlayerBackpackManager_get_LocalBackpack(nullptr);
        return backpack && backpack->fields.AmmoStorage ? &backpack->fields.AmmoStorage->fields : nullptr;
    }

    float PackOfWielded(app::LocalPlayerAgent* player)
    {
        auto* ammo = Ammo();
        if (!ammo)
            return 0;
        switch (player->fields._.Inventory->fields._WieldedSlot_k__BackingField)
        {
        case app::InventorySlot__Enum::GearStandard: return ammo->StandardAmmo->fields.AmmoInPack;
        case app::InventorySlot__Enum::GearSpecial: return ammo->SpecialAmmo->fields.AmmoInPack;
        case app::InventorySlot__Enum::GearClass: return ammo->ClassAmmo->fields.AmmoInPack;
        case app::InventorySlot__Enum::ResourcePack: return ammo->ResourcePackAmmo->fields.AmmoInPack;
        case app::InventorySlot__Enum::Consumable: return ammo->ConsumableAmmo->fields.AmmoInPack;
        default: return 0;
        }
    }

    app::Vector3 CameraForward()
    {
        auto* camera = app::Camera_get_main(nullptr);
        if (!camera)
            return { 0, 0, 1 };
        return app::Transform_get_forward(app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), nullptr), nullptr);
    }

    float Stamina(app::LocalPlayerAgent* player)
    {
        return player->fields._.Stamina ? player->fields._.Stamina->fields.m_currentStamina : -1;
    }

    void RecordMelee(app::LocalPlayerAgent* player)
    {
        using State = app::eMeleeWeaponState__Enum;
        static State last = State::None;
        auto* item = player->fields._.Inventory->fields.m_wieldedItem;
        if (ClassName(item) != "MeleeWeaponFirstPerson")
            return;
        const auto& weapon = reinterpret_cast<app::MeleeWeaponFirstPerson*>(item)->fields;
        const auto state = weapon._CurrentStateName_k__BackingField;
        const bool charging = state == State::AttackChargeUpLeft || state == State::AttackChargeUpRight;
        if (state != last)
        {
            g_rec.chargeStart = charging ? Now() : 0;
            if (state == State::AttackChargeReleaseLeft || state == State::AttackChargeReleaseRight)
                g_rec.swingDamage = weapon.m_damageToDeal;
        }
        last = state;
        if (charging && g_rec.chargeStart && !g_rec.charge
            && reinterpret_cast<app::MWS_ChargeUp*>(weapon.m_states->vector[static_cast<int>(state)])->fields.m_chargeUpDone)
            g_rec.charge = static_cast<float>(Now() - g_rec.chargeStart);
    }

    void StartRecording(app::LocalPlayerAgent* player, double seconds)
    {
        g_rec = {};
        g_rec.start = Now();
        g_rec.end = Now() + seconds;
        g_rec.startPos = player->fields._._.m_position;
        g_rec.startDir = CameraForward();
        g_rec.startClip = Clip(player);
        g_rec.startPack = PackOfWielded(player);
        g_rec.startStamina = Stamina(player);
    }

    void TickRecording()
    {
        if (!IsRecording())
            return;
        auto* player = LocalPlayer();
        if (!player)
        {
            g_rec = {};
            return Event("recorded FAILED, the player is gone");
        }

        const auto pos = player->fields._._.m_position;
        if (auto* locomotion = player->fields._.Locomotion)
        {
            const auto v = app::PlayerLocomotion_get_HorizontalVelocity(locomotion, nullptr);
            g_rec.maxSpeed = (std::max)(g_rec.maxSpeed, std::sqrt(v.x * v.x + v.z * v.z));
        }
        g_rec.maxHeight = (std::max)(g_rec.maxHeight, pos.y - g_rec.startPos.y);
        g_rec.minStamina = (std::min)(g_rec.minStamina, Stamina(player));
        RecordMelee(player);
        g_rec.maxKick = (std::max)(g_rec.maxKick, AngleBetween(g_rec.startDir, CameraForward()));
        if (Now() < g_rec.end)
            return;

        int n = 0;
        for (const auto& ray : g_rec.rays)
            if (n++ < 24)
                Event("ray " + std::string(ray.from) + " from " + ToText(ray.origin) + " dir " + ToText(ray.dir)
                    + " spread " + std::to_string(ray.spread) + " ang " + std::to_string(ray.angX) + "," + std::to_string(ray.angY)
                    + " hit " + (ray.hitsSomething ? ToText(ray.hit) : "nothing"));
        const float dx = pos.x - g_rec.startPos.x, dz = pos.z - g_rec.startPos.z;
        char line[500];
        std::snprintf(line, sizeof(line), "recorded rays=%d glueshots=%d bursts=%d reacts=%d shakes=%d speed=%.2f moved=%.2f "
            "height=%.2f kick=%.3f clip0=%d clip1=%d pack0=%.2f pack1=%.2f stamina0=%.3f lowest=%.3f stamina1=%.3f "
            "charge=%.3f damage=%.2f",
            static_cast<int>(g_rec.rays.size()), g_rec.glueShots, g_rec.glueBursts, g_rec.hitReacts, g_rec.shakes, g_rec.maxSpeed,
            std::sqrt(dx * dx + dz * dz), g_rec.maxHeight, g_rec.maxKick, g_rec.startClip, Clip(player), g_rec.startPack, PackOfWielded(player),
            g_rec.startStamina, g_rec.minStamina, Stamina(player), g_rec.charge, g_rec.swingDamage);
        g_rec = {};
        Event(line);
    }

    // ---- Stamina: it depends on whether the game thinks there is combat

    int g_drama = -1;
    void (*oDramaChangeState)(app::DRAMA_State__Enum, bool, MethodInfo*);
    void hkDramaChangeState(app::DRAMA_State__Enum state, bool sync, MethodInfo* method)
    {
        oDramaChangeState(g_drama >= 0 ? static_cast<app::DRAMA_State__Enum>(g_drama) : state, sync, method);
    }

    uint32_t (*oSound)(app::CellSoundPlayer*, uint32_t, app::Vector3, MethodInfo*);
    uint32_t hkSound(app::CellSoundPlayer* self, uint32_t id, app::Vector3 pos, MethodInfo* method)
    {
        auto* player = LocalPlayer();
        if (player && player->fields._.Breathing && player->fields._.Breathing->fields.m_sfxBreathe == self)
        {
            const auto* events = (*app::EVENTS__TypeInfo)->static_fields;
            Event(std::string("breathing ") + (id == events->STAMINA_EXHAUSTED_LOOP ? "heavy" : id == events->STAMINA_EXHAUSTED_STOP
                ? "heavy stopped" : id == events->STAMINA_FULLY_RESTED ? "rested" : std::to_string(id)));
        }
        return oSound(self, id, pos, method);
    }

    // ---- Shakes: how far one moves the view while the player stands still

    struct ShakeTest
    {
        double end = 0;
        std::string kind;
        app::Vector3 startPos{}, startDir{};
        float offset = 0, roll = 0, moved = 0, turned = 0;
    } g_shake;

    app::Vector3 CameraPosition()
    {
        auto* camera = app::Camera_get_main(nullptr);
        return camera ? app::Transform_get_position(app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(camera), nullptr), nullptr)
            : app::Vector3{};
    }

    // The numbers of the cough are the ones that the game uses
    void Shake(app::LocalPlayerAgent* player, const std::string& kind)
    {
        auto* camera = player->fields.m_FPSCamera;
        g_shake = { Now() + 1.3, kind, CameraPosition(), CameraForward() };
        if (kind == "level")
            app::FPSCamera_Shake(camera, 1, 1, 20, { 1, 1, 0 }, nullptr);
        else if (kind == "melee")
            app::FPSCamera_Shake_1(camera, 1, 1, 20, nullptr);
        else if (kind == "elevator")
            camera->fields.m_constantShakeAmount = 1;
        else if (kind == "damage")
            app::Dam_PlayerDamageLocal_Hitreact(reinterpret_cast<app::Dam_PlayerDamageLocal*>(player->fields._.Damage), 5, { 1, 0, 0 },
                true, false, false, nullptr);
        else if (kind == "cough")
            app::FPSCamera_AddHitReact(camera, 0.6f, { 0, 1, 0 }, 0, true, true, nullptr);
        else if (kind != "none")
        {
            g_shake = {};
            Event("shake FAILED, there is no " + kind);
        }
    }

    void TickShake()
    {
        if (!g_shake.end)
            return;
        auto* player = LocalPlayer();
        auto* camera = player ? player->fields.m_FPSCamera : nullptr;
        if (!camera)
        {
            g_shake = {};
            return Event("shake FAILED, the player is gone");
        }

        const auto length = [](const app::Vector3& v) { return std::sqrt(v.x * v.x + v.y * v.y + v.z * v.z); };
        const auto pos = CameraPosition();
        g_shake.offset = (std::max)(g_shake.offset, length(camera->fields.m_localShake));
        g_shake.roll = (std::max)(g_shake.roll, std::abs(camera->fields.m_localShakeRoll));
        g_shake.moved = (std::max)(g_shake.moved, length({ pos.x - g_shake.startPos.x, pos.y - g_shake.startPos.y, pos.z - g_shake.startPos.z }));
        g_shake.turned = (std::max)(g_shake.turned, AngleBetween(g_shake.startDir, CameraForward()));
        if (Now() < g_shake.end)
            return;

        if (g_shake.kind == "elevator")
            camera->fields.m_constantShakeAmount = 0;
        const auto& size = camera->fields;
        char line[300];
        std::snprintf(line, sizeof(line), "shaken kind=%s offset=%.4f roll=%.3f moved=%.4f turned=%.3f size=%.3f,%.3f,%.3f left=%d",
            g_shake.kind.c_str(), g_shake.offset, g_shake.roll, g_shake.moved, g_shake.turned,
            size.m_shakeSizeMulX, size.m_shakeSizeMulY, size.m_shakeSizeMulRoll,
            size.m_shakeInstances ? reinterpret_cast<app::List_1_System_Object_*>(size.m_shakeInstances)->fields._size : -1);
        g_shake = {};
        Event(line);
    }

    // ---- Objects of the level

    template <typename T>
    std::vector<T*> FindObjects(const char* ns, const char* name)
    {
        std::vector<T*> found;
        const Il2CppClass* klass = FindClass(ns, name);
        if (!klass)
        {
            Event(std::string("no class ") + name);
            return found;
        }
        auto* type = il2cpp_type_get_object(il2cpp_class_get_type(const_cast<Il2CppClass*>(klass)));
        auto* objects = app::Object_1_FindObjectsOfType(reinterpret_cast<app::Type*>(type), nullptr);
        for (size_t i = 0; objects && i < objects->max_length; i++)
            if (objects->vector[i])
                found.push_back(reinterpret_cast<T*>(objects->vector[i]));
        return found;
    }

    app::Vector3 PositionOf(void* component)
    {
        return app::Transform_get_position(app::Component_1_get_transform(static_cast<app::Component_1*>(component), nullptr), nullptr);
    }

    float DistanceTo(app::LocalPlayerAgent* player, const app::Vector3& pos)
    {
        const auto me = player->fields._._.m_position;
        return std::sqrt((pos.x - me.x) * (pos.x - me.x) + (pos.y - me.y) * (pos.y - me.y) + (pos.z - me.z) * (pos.z - me.z));
    }

    template <typename T>
    void SortByDistance(app::LocalPlayerAgent* player, std::vector<T*>& objects)
    {
        std::sort(objects.begin(), objects.end(), [&](T* a, T* b) { return DistanceTo(player, PositionOf(a)) < DistanceTo(player, PositionOf(b)); });
    }

    void ListObjects(app::LocalPlayerAgent* player, const std::string& ns, const std::string& name, int max)
    {
        auto objects = FindObjects<app::Component_1>(ns.c_str(), name.c_str());
        SortByDistance(player, objects);
        Event("found " + std::to_string(objects.size()) + " " + name);
        int n = 0;
        for (auto* object : objects)
        {
            if (n++ >= max)
                break;
            const auto pos = PositionOf(object);
            Event("object " + std::to_string(n - 1) + " " + name + " at " + ToText(pos) + " dist " + std::to_string(DistanceTo(player, pos))
                + " screen " + ToScreenText(pos) + " " + Str(app::Object_1_get_name(reinterpret_cast<app::Object_1*>(object), nullptr)));
        }
    }

    void Warp(app::LocalPlayerAgent* player, app::Vector3 pos, app::Vector3 look)
    {
        app::LocalPlayerAgent_TeleportTo(player, pos, nullptr);
        if (look.x != 0 || look.y != 0 || look.z != 0)
            app::FPSCamera_SetLookDirection(player->fields.m_FPSCamera, look, nullptr);
        Event("warped to " + ToText(pos));
    }

    // Lists the dimensions of the level, and goes to one of them
    void WarpToDimension(app::LocalPlayerAgent* player, int target)
    {
        auto* agent = reinterpret_cast<app::PlayerAgent*>(player);
        const int count = app::Dimension_get_DimensionCount(nullptr);
        for (int i = 0; i < count; i++)
        {
            app::Dimension* dimension = nullptr;
            if (!app::Dimension_GetDimensionFromCreationIndex(i, &dimension, nullptr) || !dimension)
                continue;
            const auto index = app::Dimension_get_DimensionIndex(dimension, nullptr);
            const auto* data = app::Dimension_get_DimensionData(dimension, nullptr);
            Event("dimension " + std::to_string(static_cast<int>(index))
                + (data && data->fields._IsOutside_k__BackingField ? " outside" : " inside"));
            if (static_cast<int>(index) != target)
                continue;

            app::ValueTuple_2_UnityEngine_Vector3_UnityEngine_Vector3_ point{};
            const bool warped = app::Dimension_GetValidDimensionWarpPoint(dimension, agent, false, &point, nullptr)
                && app::PlayerAgent_TryWarpTo(agent, index, point.Item1, point.Item2, true, nullptr);
            Event(std::string(warped ? "warped to " : "warp FAILED, to ") + ToText(point.Item1));
        }
    }

    void LookAt(app::LocalPlayerAgent* player, const app::Vector3& pos)
    {
        const auto eye = player->fields._.m_eyePosition;
        app::FPSCamera_SetLookDirection(player->fields.m_FPSCamera, { pos.x - eye.x, pos.y - eye.y, pos.z - eye.z }, nullptr);
    }

    // How many limbs are normal, weakspots and armor
    std::string LimbTypes(app::EnemyAgent* enemy)
    {
        int counts[3] = {};
        auto* limbs = enemy->fields.Damage->fields.DamageLimbs;
        for (size_t i = 0; limbs && i < limbs->max_length; i++)
            if (auto* limb = limbs->vector[i]; limb && static_cast<unsigned>(limb->fields.m_type) < 3)
                counts[static_cast<unsigned>(limb->fields.m_type)]++;
        return std::to_string(counts[0]) + "/" + std::to_string(counts[1]) + "/" + std::to_string(counts[2]);
    }

    // ---- State of the local player

    void Probe(app::LocalPlayerAgent* player)
    {
        auto* inventory = player->fields._.Inventory;
        auto* item = inventory->fields.m_wieldedItem;
        const auto name = ClassName(item);
        std::string line = "probe item=" + name + " slot=" + std::to_string(static_cast<int>(inventory->fields._WieldedSlot_k__BackingField))
            + " clip=" + std::to_string(Clip(player));
        char text[300];
        if (auto* ammo = Ammo())
        {
            std::snprintf(text, sizeof(text), " standard=%.2f special=%.2f class=%.2f resource=%.2f consumable=%.2f",
                ammo->StandardAmmo->fields.AmmoInPack, ammo->SpecialAmmo->fields.AmmoInPack, ammo->ClassAmmo->fields.AmmoInPack,
                ammo->ResourcePackAmmo->fields.AmmoInPack, ammo->ConsumableAmmo->fields.AmmoInPack);
            line += text;
        }
        if (name == "GlueGun")
            line += " pressure=" + std::to_string(reinterpret_cast<app::GlueGun*>(item)->fields.m_pressure);
        if (item && item->fields._ArchetypeData_k__BackingField)
            line += " firemode=" + std::to_string(static_cast<int>(item->fields._ArchetypeData_k__BackingField->fields._FireMode_k__BackingField))
                + " damage=" + std::to_string(item->fields._ArchetypeData_k__BackingField->fields._Damage_k__BackingField);
        line += " flashlight=" + std::to_string(inventory->fields._FlashlightEnabled_k__BackingField);
        const auto pos = player->fields._._.m_position;
        std::snprintf(text, sizeof(text), " health=%.2f infection=%.3f state=%d focus=%d x=%.2f y=%.2f z=%.2f",
            player->fields._.Damage->fields._._Health_k__BackingField, player->fields._.Damage->fields.Infection,
            player->fields._.Locomotion ? static_cast<int>(player->fields._.Locomotion->fields.m_currentStateEnum) : -1,
            static_cast<int>(app::FocusStateManager_get_CurrentState(nullptr)), pos.x, pos.y, pos.z);
        line += text;
        std::snprintf(text, sizeof(text), " stamina=%.3f breathing=%.3f drama=%d", Stamina(player),
            player->fields._.Breathing ? player->fields._.Breathing->fields.m_staminaRTPC : -1,
            static_cast<int>(app::DramaManager_get_CurrentStateEnum(nullptr)));
        Event(line + text);
    }

    void ListGear(int slot)
    {
        if (!(*app::GearManager__TypeInfo)->static_fields->Current->fields.m_offlineSetupDone)
            app::GearManager_SetupGearInOfflineMode(nullptr);
        auto* gear = app::GearManager_GetAllGearForSlot(static_cast<app::InventorySlot__Enum>(slot), nullptr);
        for (size_t i = 0; gear && i < gear->max_length; i++)
            if (gear->vector[i])
                Event("gear " + std::to_string(slot) + " " + std::to_string(i) + " " + Str(gear->vector[i]->fields._PublicGearName_k__BackingField));
    }

    // ---- Scans

    void ListScans(app::LocalPlayerAgent* player)
    {
        auto cores = FindObjects<app::CP_Bioscan_Core>("ChainedPuzzles", "CP_Bioscan_Core");
        SortByDistance(player, cores);
        int n = 0;
        for (auto* core : cores)
        {
            const auto state = app::CP_Bioscan_Core_get_State(core, nullptr);
            auto* scanner = reinterpret_cast<app::CP_PlayerScanner*>(core->fields.m_playerScanner);
            if (!scanner || (state.status == app::eBioscanStatus__Enum::Disabled && n >= 3))
                continue;
            char text[300];
            std::snprintf(text, sizeof(text), "scan %d status=%d progress=%.3f in=%d max=%d need=%d radius2=%.4g items=%d dist=%.1f", n++,
                static_cast<int>(state.status), state.progress, state.playersInScan, state.playersMax,
                static_cast<int>(scanner->fields.m_playerRequirement), scanner->fields.m_scanRadiusSqr, core->fields.m_reqItemsEnabled,
                DistanceTo(player, PositionOf(core)));
            Event(std::string(text) + " at " + ToText(PositionOf(core)));
        }
    }

    std::vector<app::ChainedPuzzleInstance*> Puzzles()
    {
        auto puzzles = FindObjects<app::ChainedPuzzleInstance>("ChainedPuzzles", "ChainedPuzzleInstance");
        // Always in the same order, and the same in every game
        std::sort(puzzles.begin(), puzzles.end(), [](auto* a, auto* b) {
            const auto x = PositionOf(a), y = PositionOf(b);
            return x.x != y.x ? x.x < y.x : x.z < y.z;
        });
        return puzzles;
    }

    void Puzzle(app::LocalPlayerAgent* player, const std::string& action, size_t index)
    {
        const auto puzzles = Puzzles();
        if (action == "finish")
        {
            for (auto* puzzle : puzzles)
                if (app::ChainedPuzzleInstance_get_IsActive(puzzle, nullptr) && !app::ChainedPuzzleInstance_get_IsSolved(puzzle, nullptr))
                    app::ChainedPuzzleInstance_AttemptInteract(puzzle, app::eChainedPuzzleInteraction__Enum::Solve, nullptr);
            return;
        }
        if (action != "list")
        {
            if (index >= puzzles.size())
                return Event("puzzle FAILED, there are " + std::to_string(puzzles.size()));
            app::ChainedPuzzleInstance_AttemptInteract(puzzles[index], action == "start" ? app::eChainedPuzzleInteraction__Enum::Activate
                : action == "solve" ? app::eChainedPuzzleInteraction__Enum::Solve : app::eChainedPuzzleInteraction__Enum::Deactivate, nullptr);
            return;
        }
        for (size_t i = 0; i < puzzles.size(); i++)
        {
            std::string cores;
            auto* array = puzzles[i]->fields.m_chainedPuzzleCores;
            for (size_t j = 0; array && j < array->max_length; j++)
                cores += " " + ClassName(array->vector[j]);
            const auto pos = PositionOf(puzzles[i]);
            Event("puzzle " + std::to_string(i) + " active=" + std::to_string(app::ChainedPuzzleInstance_get_IsActive(puzzles[i], nullptr))
                + " solved=" + std::to_string(app::ChainedPuzzleInstance_get_IsSolved(puzzles[i], nullptr)) + " dist="
                + std::to_string(DistanceTo(player, pos)) + " at " + ToText(pos) + cores);
        }
    }

    // ---- Security doors

    std::string OneLine(app::String* text)
    {
        std::string line = Str(text);
        std::replace(line.begin(), line.end(), '\n', '|');
        return line;
    }

    std::vector<app::LG_SecurityDoor*> SecurityDoors()
    {
        auto doors = FindObjects<app::LG_SecurityDoor>("LevelGeneration", "LG_SecurityDoor");
        // Always in the same order, and the same in every game
        std::sort(doors.begin(), doors.end(), [](auto* a, auto* b) {
            const auto x = PositionOf(a), y = PositionOf(b);
            return x.x != y.x ? x.x < y.x : x.z < y.z;
        });
        return doors;
    }

    // The state, and everything the game writes at the door
    void DescribeDoor(app::LocalPlayerAgent* player, app::LG_SecurityDoor* door, size_t index)
    {
        const auto& f = door->fields;
        if (ClassName(f.m_locks) != "LG_SecurityDoor_Locks")
            return Event("door " + std::to_string(index) + " has other locks: " + ClassName(f.m_locks));
        const auto& locks = reinterpret_cast<app::LG_SecurityDoor_Locks*>(f.m_locks)->fields;
        std::string line = "door " + std::to_string(index) + " status=" + std::to_string(static_cast<int>(f._LastStatus_k__BackingField))
            + "/" + std::to_string(static_cast<int>(locks.m_lastStatus)) + " type=" + std::to_string(static_cast<int>(f.m_securityDoorType));
        if (auto* to = f._Gate_k__BackingField ? f._Gate_k__BackingField->fields._.m_linksTo : nullptr; to && to->fields.m_zone)
            line += " to=" + Str(app::LG_Zone_get_AliasName(to->fields.m_zone, nullptr));
        if (ClassName(f.m_graphics) == "LG_Door_Graphics")
            if (auto* sign = reinterpret_cast<app::LG_Door_Graphics*>(f.m_graphics)->fields.m_infoSignFwd)
                line += " sign=" + OneLine(app::TMP_Text_get_text(reinterpret_cast<app::TMP_Text*>(sign), nullptr));
        if (locks.m_gateKeyItemNeeded)
            line += " key=" + Str(app::GateKeyItem_get_PublicName(locks.m_gateKeyItemNeeded, nullptr));
        if (locks.m_powerGeneratorNeeded)
            line += " generator=" + Str(locks.m_powerGeneratorNeeded->fields.m_itemKey);
        if (locks.m_bulkheadDCNeeded)
            line += " controller=" + Str(locks.m_bulkheadDCNeeded->fields.m_itemKey);
        if (auto* puzzle = locks._ChainedPuzzleToSolve_k__BackingField; puzzle && puzzle->fields._Data_k__BackingField)
        {
            const auto& data = puzzle->fields._Data_k__BackingField->fields;
            line += " puzzle=" + Str(data._PublicAlarmName_k__BackingField) + " alarm=" + std::to_string(data._TriggerAlarmOnActivate_k__BackingField)
                + " solved=" + std::to_string(app::ChainedPuzzleInstance_get_IsSolved(puzzle, nullptr));
        }
        line += " checkpoint=" + std::to_string(f._Gate_k__BackingField && f._Gate_k__BackingField->fields.IsCheckpointDoor);
        line += " wave=" + std::to_string(locks.m_hasActiveEnemyWave);
        if (locks.m_intOpenDoor)
            line += " open=" + OneLine(locks.m_intOpenDoor->fields._InteractionMessage_k__BackingField);
        if (locks.m_intCustomMessage)
            line += " message=" + OneLine(locks.m_intCustomMessage->fields.m_message);
        if (locks.m_gateKeyItemNeeded && locks.m_intUseKeyItem)
            line += " keytext=" + OneLine(locks.m_intUseKeyItem->fields.m_msgNeedItemBody);
        const auto pos = PositionOf(door);
        Event(line + " dist=" + std::to_string(DistanceTo(player, pos)) + " screen=" + ToScreenText(pos) + " at " + ToText(pos));
    }

    // False if somebody has it
    bool TakeItem(app::iPickupItemSync* itemSync)
    {
        auto* sync = reinterpret_cast<app::LG_PickupItem_Sync*>(itemSync);
        if (!sync || app::LG_PickupItem_Sync_GetCurrentState(sync, nullptr).status != app::ePickupItemStatus__Enum::PlacedInLevel)
            return false;
        app::LG_PickupItem_Sync_AttemptPickupInteraction(sync, app::ePickupItemInteractionType__Enum::Pickup,
            app::SNet_get_LocalPlayer(nullptr), {}, {}, {}, nullptr, false, false, nullptr);
        return true;
    }

    // Takes the key if it still lies somewhere. Only the player who has it can use it.
    void UseKey(app::LG_SecurityDoor* door, app::GateKeyItem* key)
    {
        for (auto* item : FindObjects<app::KeyItemPickup_Core>("", "KeyItemPickup_Core"))
            if (item->fields.m_keyItem == key && TakeItem(item->fields.m_sync))
                return Event("door takes " + Str(app::GateKeyItem_get_PublicName(key, nullptr)) + ", use it again");
        app::LG_SecurityDoor_UseChainedPuzzleOrUnlock(door, app::SNet_get_LocalPlayer(nullptr), nullptr);
    }

    // Inserts the power cell that this player carries. Without one, it takes the closest one first.
    void UseGenerator(app::LocalPlayerAgent* player, app::LG_PowerGenerator_Core* generator)
    {
        auto* self = app::SNet_get_LocalPlayer(nullptr);
        auto* carried = app::PlayerBackpackManager_GetLocalItem(app::InventorySlot__Enum::InLevelCarry, nullptr);
        if (carried && carried->fields._Instance_k__BackingField)
            return app::LG_PowerGenerator_Core_AttemptPowerCellInsert(generator, self, carried->fields._Instance_k__BackingField, nullptr);

        auto items = FindObjects<app::CarryItemPickup_Core>("", "CarryItemPickup_Core");
        SortByDistance(player, items);
        for (auto* item : items)
        {
            auto* sync = reinterpret_cast<app::LG_PickupItem_Sync*>(item->fields.m_sync);
            if (sync && Str(sync->fields.item->fields._PublicName_k__BackingField) == "Power Cell" && TakeItem(item->fields.m_sync))
                return Event("door takes " + Str(item->fields.m_itemKey) + ", use it again");
        }
        Event("door FAILED, there is no power cell");
    }

    // What the game runs when a player does the next thing that the door needs
    void UseDoor(app::LocalPlayerAgent* player, app::LG_SecurityDoor* door)
    {
        using Status = app::eDoorStatus__Enum;
        const auto& locks = reinterpret_cast<app::LG_SecurityDoor_Locks*>(door->fields.m_locks)->fields;
        auto* self = app::SNet_get_LocalPlayer(nullptr);
        switch (locks.m_lastStatus)
        {
        case Status::Closed_LockedWithKeyItem:
            return UseKey(door, locks.m_gateKeyItemNeeded);
        case Status::Closed_LockedWithNoKey: // as an event of the level
            return app::LG_SecurityDoor_UseChainedPuzzleOrUnlock(door, self, nullptr);
        case Status::Closed_LockedWithPowerGenerator:
            return UseGenerator(player, locks.m_powerGeneratorNeeded);
        case Status::Closed_LockedWithBulkheadDC:
            return app::LG_SecurityDoor_OnBulkheadDCUnlock(door, nullptr);
        case Status::Closed_LockedWithChainedPuzzle_Alarm:
        case Status::Closed_LockedWithChainedPuzzle:
            return app::LG_SecurityDoor__Setup_b__60_4(door, nullptr);
        case Status::ChainedPuzzleActivated:
            return app::ChainedPuzzleInstance_AttemptInteract(locks._ChainedPuzzleToSolve_k__BackingField,
                app::eChainedPuzzleInteraction__Enum::Solve, nullptr);
        case Status::Opening:
            return app::ChainedPuzzleInstance_AttemptInteract(door->fields.m_checkpointPuzzle, app::eChainedPuzzleInteraction__Enum::Solve, nullptr);
        case Status::Closed:
        case Status::Unlocked:
            return app::LG_SecurityDoor__Setup_b__60_7(door, true, nullptr);
        default:
            return Event("door FAILED, there is nothing to do");
        }
    }

    void Door(app::LocalPlayerAgent* player, const std::string& action, size_t index, float distance)
    {
        const auto doors = SecurityDoors();
        if (action == "list")
        {
            for (size_t i = 0; i < doors.size(); i++)
                DescribeDoor(player, doors[i], i);
            return;
        }
        if (index >= doors.size())
            return Event("door FAILED, there are " + std::to_string(doors.size()));
        auto* door = doors[index];
        if (action == "use")
            UseDoor(player, door);
        else if (action == "lock")
            app::LG_SecurityDoor_LockDoorWithNoKey(door, app::SNet_get_LocalPlayer(nullptr), nullptr);
        else if (action == "goto")
        {
            // In front of it. With a negative distance, on the other side.
            auto* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(door), nullptr);
            const auto pos = PositionOf(door), forward = app::Transform_get_forward(transform, nullptr);
            const float sign = distance < 0 ? -1.0f : 1.0f;
            Warp(player, { pos.x + forward.x * distance, pos.y + 0.3f, pos.z + forward.z * distance }, { -sign * forward.x, 0, -sign * forward.z });
        }
        else
            DescribeDoor(player, door, index);
    }

    // ---- Hacking

    app::HackingTool* WieldedHackingTool(app::LocalPlayerAgent* player)
    {
        auto* item = player->fields._.Inventory->fields.m_wieldedItem;
        return ClassName(item) == "HackingTool" ? reinterpret_cast<app::HackingTool*>(item) : nullptr;
    }

    void HackInfo(app::LocalPlayerAgent* player)
    {
        auto* tool = WieldedHackingTool(player);
        if (!tool)
            return Event("hack no tool in hand");
        std::string games;
        auto* array = tool->fields.m_smallMinigames;
        for (size_t i = 0; array && i < array->max_length; i++)
            games += (i ? "," : "") + ClassName(array->vector[i]);
        const auto active = ClassName(tool->fields.m_activeMinigame);
        std::string done = "-";
        if (active == "HackingMinigame_TimingGrid")
            done = std::to_string(reinterpret_cast<app::HackingMinigame_TimingGrid*>(tool->fields.m_activeMinigame)->fields.m_puzzleDone);
        Event("hack state=" + std::to_string(static_cast<int>(tool->fields.m_state)) + " hacking=" + std::to_string(tool->fields.m_isHacking)
            + " game=" + active + " done=" + done + " all=" + games);
    }

    // Uses a lock like a player who held the key for it long enough. Starts with the closest one that is still locked.
    void Hack(app::LocalPlayerAgent* player, const std::string& action)
    {
        static app::LG_WeakLock* lock = nullptr;
        if (action == "info")
            return HackInfo(player);
        if (action == "solve")
        {
            // Hits all three rows, like a player who solves it without the mod
            auto* tool = WieldedHackingTool(player);
            if (!tool || ClassName(tool->fields.m_activeMinigame) != "HackingMinigame_TimingGrid")
                return Event("hack FAILED, there is no minigame");
            for (int i = 0; i < 3; i++)
                app::HackingMinigame_TimingGrid_OnHit(reinterpret_cast<app::HackingMinigame_TimingGrid*>(tool->fields.m_activeMinigame), nullptr);
            return;
        }
        if (action == "miss")
        {
            auto* tool = WieldedHackingTool(player);
            if (!tool || ClassName(tool->fields.m_activeMinigame) != "HackingMinigame_TimingGrid")
                return Event("hack FAILED, there is no minigame");
            app::HackingMinigame_TimingGrid_OnMiss(reinterpret_cast<app::HackingMinigame_TimingGrid*>(tool->fields.m_activeMinigame), nullptr);
            return;
        }
        if (action == "goto")
        {
            lock = nullptr;
            auto locks = FindObjects<app::LG_WeakLock>("LevelGeneration", "LG_WeakLock");
            SortByDistance(player, locks);
            int hackable = 0;
            for (auto* candidate : locks)
            {
                if (app::LG_WeakLock_get_Status(candidate, nullptr) != app::eWeakLockStatus__Enum::LockedHackable || !candidate->fields.m_intHack)
                    continue;
                hackable++;
                if (!lock)
                    lock = candidate;
            }
            Event("locks " + std::to_string(locks.size()) + " to hack " + std::to_string(hackable));
            if (!lock)
                return Event("hack FAILED, there is no lock");
            const auto pos = PositionOf(lock->fields.m_intHack);
            Event("lock at " + ToText(pos) + " dist " + std::to_string(DistanceTo(player, pos)));
            return;
        }
        if (!lock)
            return Event("hack FAILED, go to one first");
        if (action == "start")
            app::Interact_Hack_TriggerInteractionAction(lock->fields.m_intHack, reinterpret_cast<app::PlayerAgent*>(player), nullptr);
        else
            Event("lock status=" + std::to_string(static_cast<int>(app::LG_WeakLock_get_Status(lock, nullptr))));
    }

    // ---- Holding the use key: what it can be held for, and when something comes of it

    void ListInteractions(app::LocalPlayerAgent* player, int max)
    {
        auto all = FindObjects<app::Interact_Timed>("", "Interact_Timed");
        SortByDistance(player, all);
        int n = 0;
        for (auto* interact : all)
        {
            const auto& f = interact->fields;
            if (!f._.m_isActive || n++ >= max)
                continue;
            const auto pos = PositionOf(interact);
            Event("interaction " + ClassName(interact) + " seconds=" + std::to_string(f.m_interactDuration) + " at " + ToText(pos)
                + " dist " + std::to_string(DistanceTo(player, pos)) + " " + Str(f._InteractionMessage_k__BackingField));
        }
        Event("interactions " + std::to_string(all.size()));
    }

    struct Watch
    {
        double end = 0;
        std::vector<app::LG_PowerGenerator_Core*> generators; // finding them takes longer than a frame
        std::map<std::string, std::string> last;
    } g_watch;

    // The time is the same in both games, in ms
    void WatchEvent(const std::string& text)
    {
        char line[64];
        std::snprintf(line, sizeof(line), "watch %.1f press %.1f ", Now() * 1000, g_pressTime * 1000);
        Event(line + text);
    }

    void (*oInteracted)(app::Interact_Timed*, app::PlayerAgent*, MethodInfo*);
    void hkInteracted(app::Interact_Timed* self, app::PlayerAgent* source, MethodInfo* method)
    {
        if (g_watch.end)
            WatchEvent("done " + ClassName(self) + " seconds=" + std::to_string(self->fields.m_interactDuration));
        oInteracted(self, source, method);
    }

    void (*oSentryPlaced)(app::SentryGunInstance*, app::pGearSpawnData, MethodInfo*);
    void hkSentryPlaced(app::SentryGunInstance* self, app::pGearSpawnData data, MethodInfo* method)
    {
        if (g_watch.end)
            WatchEvent("sentry placed");
        oSentryPlaced(self, data, method);
    }

    void (*oSentryGone)(app::SentryGunInstance*, MethodInfo*);
    void hkSentryGone(app::SentryGunInstance* self, MethodInfo* method)
    {
        if (g_watch.end)
            WatchEvent("sentry gone");
        oSentryGone(self, method);
    }

    void (*oMinePlaced)(app::MineDeployerInstance*, app::pItemSpawnData, MethodInfo*);
    void hkMinePlaced(app::MineDeployerInstance* self, app::pItemSpawnData data, MethodInfo* method)
    {
        if (g_watch.end)
            WatchEvent("mine placed");
        oMinePlaced(self, data, method);
    }

    void TickWatch()
    {
        if (!g_watch.end)
            return;
        std::map<std::string, std::string> now;
        auto* players = (*app::PlayerManager_2__TypeInfo)->static_fields->PlayerAgentsInLevel;
        for (int i = 0; players && i < players->fields._size; i++)
        {
            auto* player = players->fields._items->vector[i];
            if (!player || !player->fields.Damage || !player->fields.Inventory)
                continue;
            const auto name = "player" + std::to_string(app::PlayerAgent_get_PlayerSlotIndex(player, nullptr)) + " ";
            now[name + "state"] = std::to_string(player->fields.Locomotion ? static_cast<int>(player->fields.Locomotion->fields.m_currentStateEnum) : -1);
            now[name + "health"] = std::to_string(player->fields.Damage->fields._._Health_k__BackingField);
            now[name + "holds"] = ClassName(player->fields.Inventory->fields.m_wieldedItem);
            if (auto* revive = player->fields.ReviveInteraction; revive && revive->fields._.m_timerIsActive)
                now[name + "revived"] = std::to_string(static_cast<int>(revive->fields._.m_timerProgressRel * 10) * 10) + " percent by "
                    + std::to_string(revive->fields._.m_interactors ? revive->fields._.m_interactors->fields._size : 0);
        }
        if (const auto* ammo = Ammo())
        {
            now["own tool ammo"] = std::to_string(ammo->ClassAmmo->fields.AmmoInPack);
            now["own pack ammo"] = std::to_string(ammo->ResourcePackAmmo->fields.AmmoInPack);
            now["own consumables"] = std::to_string(ammo->ConsumableAmmo->fields.AmmoInPack);
        }
        int powered = 0;
        for (auto* generator : g_watch.generators)
            powered += generator->fields.m_stateReplicator
                && generator->fields.m_stateReplicator->fields.m_currentState.status == app::ePowerGeneratorStatus__Enum::Powered;
        now["powered generators"] = std::to_string(powered);

        for (const auto& [key, value] : now)
            if (auto& last = g_watch.last[key]; last != value)
                WatchEvent(key + " " + (last = value));
        if (Now() >= g_watch.end)
        {
            g_watch = {};
            Event("watched");
        }
    }

    // ---- Typing

    void SettingsField(bool on)
    {
        static app::CM_SettingsInputField* field = nullptr;
        if (on)
        {
            std::vector<app::CM_SettingsInputField*> fields;
            for (auto* page : FindObjects<app::CM_PageSettings>("CellMenu", "CM_PageSettings"))
            {
                // Only the boxes of the part that is open can be used
                auto* windows = page->fields.m_allSettingsWindows;
                for (int i = 0; windows && i < windows->fields._size && fields.empty(); i++)
                {
                    app::CM_PageSettings_ShowSettingsWindow(page, windows->fields._items->vector[i], nullptr);
                    fields = FindObjects<app::CM_SettingsInputField>("CellMenu", "CM_SettingsInputField");
                }
            }
            Event("found " + std::to_string(fields.size()) + " text boxes");
            if (fields.empty())
                return;
            field = fields.front();
        }
        if (field)
            app::CM_SettingsInputField_SetReadingActive(field, on, nullptr);
    }

    // ---- Terminals, and the objectives that need a code there

    app::LG_ComputerTerminal* g_terminal = nullptr; // the one that is in use

    // Always in the same order, and the same in every game
    std::vector<app::LG_ComputerTerminal*> Terminals()
    {
        auto terminals = FindObjects<app::LG_ComputerTerminal>("LevelGeneration", "LG_ComputerTerminal");
        std::sort(terminals.begin(), terminals.end(), [](auto* a, auto* b) {
            const auto x = PositionOf(a), y = PositionOf(b);
            return x.x != y.x ? x.x < y.x : x.z < y.z;
        });
        return terminals;
    }

    // What this game compares the input with
    std::string TerminalText(app::LG_ComputerTerminal* terminal)
    {
        const auto& f = terminal->fields;
        std::string line = Str(f._ItemKey_k__BackingField) + " state=" + std::to_string(static_cast<int>(f._CurrentStateName_k__BackingField))
            + " used=" + (f.m_localInteractionSource ? "1" : "0");
        if (f.m_password)
            line += " locked=" + std::to_string(f._IsPasswordProtected_k__BackingField) + " password=" + Str(f.m_password);
        if (auto* puzzle = f._UplinkPuzzle_k__BackingField)
        {
            const auto& p = puzzle->fields;
            auto* rounds = p.m_rounds;
            line += " uplink connected=" + std::to_string(p._Connected_k__BackingField) + " solved=" + std::to_string(p._Solved_k__BackingField)
                + " ip=" + Str(p._TerminalUplinkIP_k__BackingField) + " round=" + std::to_string(p.m_roundIndex) + "/" + std::to_string(rounds->fields._size);
            auto* round = app::TerminalUplinkPuzzle_get_CurrentRound(puzzle, nullptr);
            line += " shown=" + std::to_string(round->fields._ShowGui_k__BackingField) + " code=" + Str(app::TerminalUplinkPuzzleRound_get_CorrectCode(round, nullptr));
            if (auto* receiver = f._CorruptedUplinkReceiver_k__BackingField)
                line += " receiver=" + Str(receiver->fields._ItemKey_k__BackingField);
        }
        if (auto* reactor = f._ConnectedReactor_k__BackingField)
        {
            const auto& r = reactor->fields;
            line += " reactor status=" + std::to_string(static_cast<int>(r.m_currentState.status)) + " wave=" + std::to_string(r.m_currentWaveCount)
                + "/" + std::to_string(r.m_waveCountMax) + " ready=" + std::to_string(r._ReadyForVerification_k__BackingField)
                + " code=" + Str(r._CurrentStateOverrideCode_k__BackingField);
            if (r.m_currentWaveData && r.m_currentWaveData->fields.HasVerificationTerminal)
                line += " log=" + Str(r.m_currentWaveData->fields.VerificationTerminalSerial) + "/" + Str(r.m_currentWaveData->fields.VerificationTerminalFileName);
        }
        return line;
    }

    void ListTerminals(app::LocalPlayerAgent* player, bool all)
    {
        const auto terminals = Terminals();
        Event("terminals " + std::to_string(terminals.size()));
        for (size_t i = 0; i < terminals.size(); i++)
        {
            const auto& f = terminals[i]->fields;
            if (all || f.m_password || f._UplinkPuzzle_k__BackingField || f._ConnectedReactor_k__BackingField || f.m_localInteractionSource)
                Event("terminal " + std::to_string(i) + " dist " + std::to_string(static_cast<int>(DistanceTo(player, PositionOf(terminals[i]))))
                    + " " + TerminalText(terminals[i]));
        }
    }

    void Terminal(app::LocalPlayerAgent* player, const std::string& action, int index)
    {
        if (action == "off")
        {
            if (g_terminal)
                app::LG_ComputerTerminal_ExitFPSView(g_terminal, nullptr);
            return;
        }
        auto terminals = Terminals();
        if (index < 0)
            SortByDistance(player, terminals);
        if (terminals.empty() || index >= static_cast<int>(terminals.size()))
            return Event("there is no such terminal");
        g_terminal = terminals[(std::max)(index, 0)];
        if (action == "goto")
        {
            auto pos = app::Transform_get_position(g_terminal->fields.m_CameraAlign, nullptr);
            const auto there = PositionOf(g_terminal);
            pos.y = there.y;
            return Warp(player, pos, { there.x - pos.x, 0, there.z - pos.z });
        }
        Event("terminal at " + ToText(PositionOf(g_terminal)) + " dist " + std::to_string(DistanceTo(player, PositionOf(g_terminal))));
        app::LG_ComputerTerminal_OnInteract(g_terminal, reinterpret_cast<app::PlayerAgent*>(player), nullptr);
        app::LG_ComputerTerminal_EnterFPSView(g_terminal, nullptr);
    }

    // Types a line at the terminal in use, and presses Enter
    void TypeLine(const std::string& text)
    {
        if (!g_terminal || !g_terminal->fields.m_localInteractionSource)
            return Event("type FAILED, no terminal in use");
        auto* state = g_terminal->fields._.m_currentState;
        const auto name = g_terminal->fields._CurrentStateName_k__BackingField;
        g_terminal->fields.m_currentLine = NewStr(text.c_str());
        if (name == app::TERM_State__Enum::PlayerInteracting)
            app::LG_TERM_PlayerInteracting_OnReturn(reinterpret_cast<app::LG_TERM_PlayerInteracting*>(state), nullptr);
        else if (name == app::TERM_State__Enum::EnterPassword)
            app::LG_TERM_EnterPassword_OnReturn(reinterpret_cast<app::LG_TERM_EnterPassword*>(state), nullptr);
        else
            return Event("type FAILED, the terminal is in state " + std::to_string(static_cast<int>(name)));
        Event("typed " + text);
    }

    // The last lines on the terminal
    void ReadScreen(int count)
    {
        auto* buffer = g_terminal ? g_terminal->fields.m_command->fields.m_screenBuffer : nullptr;
        const int size = buffer ? buffer->fields._size : 0;
        for (int i = (std::max)(0, size - count); i < size; i++)
            Event("screen | " + Str(reinterpret_cast<app::String*>(buffer->fields._items->vector[i])));
    }

    // Ends the current part of a reactor's wave early. Only works on the host.
    void SkipReactorWait()
    {
        for (auto* terminal : Terminals())
        {
            auto* reactor = terminal->fields._ConnectedReactor_k__BackingField;
            if (!reactor)
                continue;
            const auto status = reactor->fields.m_currentState.status;
            if (status == app::eReactorStatus__Enum::Startup_intro)
                app::LG_WardenObjective_Reactor_AttemptInteract(reactor, app::eReactorInteraction__Enum::Intensify_startup, 0, nullptr);
            else if (status == app::eReactorStatus__Enum::Startup_intense)
                app::LG_WardenObjective_Reactor_AttemptInteract(reactor, app::eReactorInteraction__Enum::WaitForVerify_startup, 0, nullptr);
            else if (status == app::eReactorStatus__Enum::Shutdown_intro)
                app::LG_WardenObjective_Reactor_AttemptInteract(reactor, app::eReactorInteraction__Enum::WaitForVerify_shutdown, 0, nullptr);
        }
    }

    // ---- Enemies

    std::vector<app::EnemyAgent*> EnemiesWithin(app::LocalPlayerAgent* player, float maxDist)
    {
        std::vector<app::EnemyAgent*> found;
        auto* nodes = (*app::StaticUpdateManager__TypeInfo)->static_fields->courseNodes;
        for (int i = 0; nodes && i < nodes->fields._size; i++)
        {
            auto* node = nodes->fields._items->vector[i];
            auto* list = node ? node->fields.m_enemiesInNode : nullptr;
            for (int j = 0; list && j < list->fields._size; j++)
            {
                auto* enemy = list->fields._items->vector[j];
                if (enemy && enemy->fields.m_alive && enemy->fields.Damage && DistanceTo(player, enemy->fields._.m_position) <= maxDist)
                    found.push_back(enemy);
            }
        }
        return found;
    }

    void ListEnemies(app::LocalPlayerAgent* player, float maxDist)
    {
        for (auto* enemy : EnemiesWithin(player, maxDist))
        {
            const auto pos = enemy->fields._.m_position;
            Event("enemy " + std::to_string(app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(enemy), nullptr)) + " "
                + Str(app::Object_1_get_name(reinterpret_cast<app::Object_1*>(enemy), nullptr)) + " at " + ToText(pos) + " dist "
                + std::to_string(DistanceTo(player, pos)) + " screen " + ToScreenText(pos) + " faces "
                + ToText(app::Transform_get_forward(app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(enemy), nullptr), nullptr))
                + " health " + std::to_string(enemy->fields.Damage->fields._._Health_k__BackingField) + " limbs " + LimbTypes(enemy));
        }
    }

    // How far the position that the game keeps for an enemy is from where the enemy really is
    struct Drift
    {
        std::string name;
        app::Vector3 kept{}, shown{};
        int frames = 0, updates = 0; // updates of the kept position
        float moved = 0, sum = 0, max = 0;
    };
    std::map<app::EnemyAgent*, Drift> g_drift;
    double g_driftEnd = 0;

    float Distance(const app::Vector3& a, const app::Vector3& b)
    {
        return std::sqrt((a.x - b.x) * (a.x - b.x) + (a.y - b.y) * (a.y - b.y) + (a.z - b.z) * (a.z - b.z));
    }

    void TickDrift()
    {
        auto* player = LocalPlayer();
        if (!g_driftEnd || !player)
            return;
        for (auto* enemy : EnemiesWithin(player, 1000))
        {
            const auto kept = enemy->fields._.m_position;
            const auto shown = PositionOf(enemy);
            auto& drift = g_drift[enemy];
            if (!drift.frames++)
                drift.name = Str(app::Object_1_get_name(reinterpret_cast<app::Object_1*>(enemy), nullptr))
                    + (enemy->fields.TransfromSync ? " flyer" : "");
            else
            {
                drift.updates += Distance(kept, drift.kept) > 0;
                drift.moved += Distance(shown, drift.shown);
            }
            drift.kept = kept;
            drift.shown = shown;
            const float off = Distance(kept, shown);
            drift.sum += off;
            drift.max = (std::max)(drift.max, off);
        }
        if (Now() < g_driftEnd)
            return;
        for (const auto& [enemy, drift] : g_drift)
        {
            char line[200];
            std::snprintf(line, sizeof(line), "drift %s frames %d updates %d moved %.2f off by %.2f on average, %.2f at most",
                drift.name.c_str(), drift.frames, drift.updates, drift.moved, drift.sum / drift.frames, drift.max);
            Event(line);
        }
        Event("drift done " + std::to_string(g_drift.size()));
        g_drift.clear();
        g_driftEnd = 0;
    }

    // Only works on the host
    void KillEnemies(app::LocalPlayerAgent* player, float maxDist)
    {
        const auto enemies = EnemiesWithin(player, maxDist);
        for (auto* enemy : enemies)
            app::Dam_EnemyDamageBase_InstantDead(enemy->fields.Damage, true, nullptr);
        Event("killed " + std::to_string(enemies.size()));
    }

    // Puts enemies around the player in a circle, where nothing is between them and the player
    void SpawnRing(app::LocalPlayerAgent* player, int id, float dist, int count, int mode)
    {
        const auto eye = player->fields._.m_eyePosition;
        std::vector<app::Vector3> places;
        for (int yaw = 0; yaw < 360; yaw += 5)
        {
            const auto dir = Turned(static_cast<float>(yaw));
            app::RaycastHit wall{}, floor{};
            if (BulletRay({ eye.x, eye.y - 0.9f, eye.z }, dir, dist + 0.7f, wall) || BulletRay(eye, dir, dist + 0.7f, wall))
                continue;
            if (BulletRay({ eye.x + dir.x * dist, eye.y, eye.z + dir.z * dist }, { 0, -1, 0 }, 2.5f, floor))
                places.push_back(floor.m_Point);
        }
        int placed = 0;
        for (; placed < count && !places.empty(); placed++)
        {
            const auto pos = places[placed * places.size() / count];
            app::EnemyAllocator_SpawnEnemy((*app::EnemyAllocator__TypeInfo)->static_fields->Current, id,
                player->fields._.m_courseNode, static_cast<app::AgentMode__Enum>(mode), pos,
                app::Quaternion_LookRotation_1({ eye.x - pos.x, 0, eye.z - pos.z }, nullptr), nullptr, -1, nullptr);
        }
        Event("ring of " + std::to_string(placed) + ", " + std::to_string(places.size()) + " of 72 directions are free");
    }

    // Scouts only walk around and use their feelers as a group with a path
    void SpawnScoutGroup(app::LocalPlayerAgent* player, float dist)
    {
        auto* blocks = (*app::GameDataBlockBase_1_EnemyGroupDataBlock___TypeInfo)->static_fields->Wrapper->fields._Blocks_k__BackingField;
        for (int i = 0; i < blocks->fields._size; i++)
        {
            auto* block = blocks->fields._items->vector[i];
            auto* roles = block->fields._Roles_k__BackingField;
            if (!roles || roles->fields._size != 1 || roles->fields._items->vector[0]->fields._Role_k__BackingField != app::eEnemyRole__Enum::Scout)
                continue;
            const auto& at = player->fields._._.m_position;
            const auto away = Turned(0);
            app::Mastermind_SpawnGroup((*app::Mastermind__TypeInfo)->static_fields->Current, { at.x + away.x * dist, at.y, at.z + away.z * dist },
                player->fields._.m_courseNode, app::EnemyGroupType__Enum::Patrolling, app::eEnemyGroupSpawnType__Enum::RandomInArea,
                block, 1, {}, nullptr, nullptr);
            return Event("scout group " + Str(block->fields._._name_k__BackingField));
        }
        Event("scout group FAILED, there is no such group");
    }

    void OpenSecurityDoor(app::LocalPlayerAgent* player)
    {
        auto doors = FindObjects<app::LG_SecurityDoor>("LevelGeneration", "LG_SecurityDoor");
        SortByDistance(player, doors);
        if (doors.empty())
            return Event("opendoor FAILED, there is no security door");
        Event("opendoor dist " + std::to_string(DistanceTo(player, PositionOf(doors.front()))));
        app::LG_SecurityDoor_ForceOpenSecurityDoor(doors.front(), nullptr);
    }

    // Hits the closest enemy like a bullet of the player
    void HitEnemy(app::LocalPlayerAgent* player, float damage)
    {
        auto enemies = EnemiesWithin(player, 60);
        if (enemies.empty())
            return Event("there is no enemy");
        auto* enemy = *std::min_element(enemies.begin(), enemies.end(), [&](auto* a, auto* b)
            { return DistanceTo(player, a->fields._.m_position) < DistanceTo(player, b->fields._.m_position); });
        auto* limbs = enemy->fields.Damage->fields.DamageLimbs;
        const auto dir = Turned(0);
        app::Dam_EnemyDamageLimb_BulletDamage(limbs->vector[0], damage, reinterpret_cast<app::Agent*>(player),
            enemy->fields._.m_position, dir, { -dir.x, 0, -dir.z }, false, 1, 1, 0, nullptr);
        Event("hit enemy " + std::to_string(app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(enemy), nullptr)) + " alive "
            + std::to_string(enemy->fields.m_alive));
    }

    // What the enemies are doing. Only the host knows their behaviour, the others just see how they move.
    void ListSleepers(app::LocalPlayerAgent* player, float maxDist, bool each)
    {
        std::map<std::string, int> counts;
        for (auto* enemy : EnemiesWithin(player, maxDist))
        {
            using Move = app::ES_StateEnum__Enum;
            const auto move = app::EnemyLocomotion_get_CurrentStateEnum(enemy->fields.Locomotion, nullptr);
            const auto behaviour = enemy->fields.AI->fields.m_behaviour->fields.m_currentStateName;
            const std::string name = move == Move::HibernateWakeUp ? "waking" : move == Move::ScoutScream ? "screaming"
                : move == Move::ScoutDetection ? "feeling" : move == Move::Hibernate ? "asleep"
                : behaviour == app::EB_States__Enum::Patrolling || behaviour == app::EB_States__Enum::Patrolling_Investigate ? "patrolling"
                : "awake";
            counts[name]++;
            if (each)
                Event("sleeper " + std::to_string(app::Agent_get_GlobalID(reinterpret_cast<app::Agent*>(enemy), nullptr)) + " " + name
                    + " dist " + std::to_string(DistanceTo(player, enemy->fields._.m_position)) + " behaviour " + std::to_string(static_cast<int>(behaviour))
                    + " move " + std::to_string(static_cast<int>(move)) + " health " + std::to_string(enemy->fields.Damage->fields._._Health_k__BackingField));
        }
        std::string line = "sleepers";
        for (const auto& [name, count] : counts)
            line += " " + name + "=" + std::to_string(count);
        Event(line);
    }

    // Every noise of a thing that the enemies get to hear. Those of the players' agents don't come through here.
    void (*oProcessNoise)(app::NM_NoiseData, MethodInfo*);
    void hkProcessNoise(app::NM_NoiseData noise, MethodInfo* method)
    {
        Event("noise heard at " + ToText(noise.position) + " radius " + std::to_string(noise.radiusMin) + " to " + std::to_string(noise.radiusMax)
            + (noise.type == app::NM_NoiseType__Enum::InstaDetect ? " wakes all" : ""));
        oProcessNoise(noise, method);
    }

    // Uses the closest thing that makes a noise, in the way the game does
    void MakeNoise(app::LocalPlayerAgent* player, const std::string& kind, float min, float max)
    {
        auto* agent = reinterpret_cast<app::PlayerAgent*>(player);
        const auto closest = [&]<typename T>(std::vector<T*> found) -> T*
        {
            SortByDistance(player, found);
            Event("noise " + kind + (found.empty() ? " FAILED, there is none" : " dist " + std::to_string(DistanceTo(player, PositionOf(found.front())))));
            return found.empty() ? nullptr : found.front();
        };
        if (kind == "door")
        {
            auto doors = FindObjects<app::LG_WeakDoor>("LevelGeneration", "LG_WeakDoor");
            const auto broken = std::erase_if(doors, [](auto* door) { return door->fields._LastStatus_k__BackingField == app::eDoorStatus__Enum::Destroyed; });
            Event("doors already broken " + std::to_string(broken));
            if (auto* door = closest(doors))
                for (int i = 0; i < 60; i++)
                    app::LG_WeakDoor_AttemptDamage(door, app::eDoorDamageType__Enum::EnemyHeavy, player->fields._._.m_position,
                        reinterpret_cast<app::Agent*>(player), nullptr);
        }
        else if (kind == "mine")
        {
            if (auto* mine = closest(FindObjects<app::MineDeployerInstance>("", "MineDeployerInstance")))
                app::MineDeployerInstance_SyncedTrigger(mine, agent, nullptr);
        }
        else if (kind == "spitter")
        {
            if (auto* spitter = closest(FindObjects<app::InfectionSpitter>("", "InfectionSpitter")))
                app::InfectionSpitter_OnIncomingDamage(spitter, 10, nullptr);
        }
        else if (kind == "here")
        {
            app::NM_NoiseData noise{};
            noise.node = player->fields._.m_courseNode;
            noise.position = player->fields._._.m_position;
            noise.radiusMin = min;
            noise.radiusMax = max;
            noise.yScale = 1;
            noise.type = app::NM_NoiseType__Enum::Detectable;
            noise.includeToNeightbourAreas = true;
            app::NoiseManager_MakeNoise(noise, nullptr);
        }
    }

    void ListEnemyTypes()
    {
        auto* wrapper = (*app::GameDataBlockBase_1_EnemyDataBlock___TypeInfo)->static_fields->Wrapper;
        auto* blocks = wrapper ? wrapper->fields._Blocks_k__BackingField : nullptr;
        for (int i = 0; blocks && i < blocks->fields._size; i++)
        {
            const auto& block = blocks->fields._items->vector[i]->fields._;
            Event("type " + std::to_string(block._persistentID_k__BackingField) + " " + Str(block._name_k__BackingField));
        }
    }

    // Returns false if it isn't one of these commands
    bool RunFeatureCommand(const std::string& cmd)
    {
        std::istringstream in(cmd);
        std::string op;
        in >> op;
        if (op == "page")
        {
            // The pages of the game's own menu. 0 closes it.
            int page = 0;
            in >> page;
            if (page)
                app::FocusStateManager_EnterMenu(static_cast<app::eCM_MenuPage__Enum>(page), true, nullptr);
            else
                app::FocusStateManager_ExitMenu(true, nullptr);
            return true;
        }
        if (op == "keydown" || op == "keyup")
        {
            std::string key;
            in >> key;
            const auto code = std::strtoul(key.c_str(), nullptr, 0);
            PostMessageW(GameWindow(), op == "keydown" ? WM_KEYDOWN : WM_KEYUP, code, op == "keydown" ? 1 : 0xC0000001);
            return true;
        }
        if (op == "settingsfield")
        {
            std::string state;
            in >> state;
            SettingsField(state == "on");
            return true;
        }

        static const char* commands[] = { "hold", "record", "probe", "warp", "lookat", "find", "scans", "puzzle", "door", "hack", "gears",
            "dimension", "item", "load", "realterminal", "terminals", "type", "screen", "reactor", "enemies", "drift", "killall", "types",
            "shake", "drama", "tap", "interactions", "watch",
            "ring", "sleepers", "scoutgroup", "opendoor", "noise", "hitenemy" };
        if (std::find(std::begin(commands), std::end(commands), op) == std::end(commands))
            return false;
        auto* player = LocalPlayer();
        if (!player)
        {
            Event(op + " FAILED, there is no player yet");
            return true;
        }
        if (op == "hold")
        {
            HoldAll(in);
        }
        else if (op == "record")
        {
            // What follows is the same as for hold
            double length = 0;
            in >> length;
            StartRecording(player, length);
            HoldAll(in);
        }
        else if (op == "tap")
            in >> g_taps.action >> g_taps.left >> g_taps.gap;
        else if (op == "interactions")
        {
            int max = 10;
            in >> max;
            ListInteractions(player, max);
        }
        else if (op == "watch")
        {
            double seconds = 5;
            in >> seconds;
            g_watch = { 0, FindObjects<app::LG_PowerGenerator_Core>("LevelGeneration", "LG_PowerGenerator_Core") };
            g_watch.end = Now() + seconds;
        }
        else if (op == "probe")
            Probe(player);
        else if (op == "warp")
        {
            app::Vector3 pos{}, look{};
            in >> pos.x >> pos.y >> pos.z >> look.x >> look.y >> look.z;
            Warp(player, pos, look);
        }
        else if (op == "dimension")
        {
            int target;
            WarpToDimension(player, in >> target ? target : -1);
        }
        else if (op == "lookat")
        {
            app::Vector3 pos{};
            in >> pos.x >> pos.y >> pos.z;
            LookAt(player, pos);
        }
        else if (op == "find")
        {
            std::string ns, name;
            int max = 30;
            in >> ns >> name >> max;
            ListObjects(player, ns == "-" ? "" : ns, name, max); // - for the global namespace
        }
        else if (op == "scans")
            ListScans(player);
        else if (op == "puzzle")
        {
            std::string action;
            size_t index = 0;
            in >> action >> index;
            Puzzle(player, action, index);
        }
        else if (op == "door")
        {
            std::string action;
            size_t index = 0;
            float distance = 5;
            in >> action >> index >> distance;
            Door(player, action, index, distance);
        }
        else if (op == "hack")
        {
            std::string action;
            in >> action;
            Hack(player, action);
        }
        else if (op == "gears")
        {
            int slot = 1;
            in >> slot;
            ListGear(slot);
        }
        else if (op == "item")
        {
            unsigned id = 0;
            float ammo = 1;
            in >> id >> ammo;
            app::PlayerBackpackManager_AddDebugItem(id, ammo, nullptr);
        }
        else if (op == "load")
        {
            // Fills the magazine without reloading
            if (Clip(player) >= 0)
            {
                auto* gun = reinterpret_cast<app::BulletWeapon*>(player->fields._.Inventory->fields.m_wieldedItem);
                app::BulletWeapon_SetCurrentClip(gun, app::BulletWeapon_GetMaxClip(gun, nullptr), nullptr);
            }
        }
        else if (op == "realterminal")
        {
            std::string action;
            int index = -1;
            if (in >> action >> index; in.fail())
                index = -1;
            Terminal(player, action, index);
        }
        else if (op == "terminals")
        {
            std::string which;
            in >> which;
            ListTerminals(player, which == "all");
        }
        else if (op == "type")
        {
            std::string text;
            std::getline(in >> std::ws, text);
            TypeLine(text);
        }
        else if (op == "screen")
        {
            int count = 12;
            in >> count;
            ReadScreen(count);
        }
        else if (op == "reactor")
            SkipReactorWait();
        else if (op == "types")
            ListEnemyTypes();
        else if (op == "shake")
        {
            std::string kind;
            in >> kind;
            Shake(player, kind);
        }
        else if (op == "drama")
        {
            int mood = -1;
            g_drama = in >> mood ? mood : -1;
            if (g_drama >= 0)
                app::DramaManager_ChangeState(static_cast<app::DRAMA_State__Enum>(g_drama), false, nullptr);
        }
        else if (op == "enemies")
        {
            float dist = 60;
            in >> dist;
            ListEnemies(player, dist);
        }
        else if (op == "drift")
        {
            double seconds = 5;
            in >> seconds;
            g_drift.clear();
            g_driftEnd = Now() + seconds;
        }
        else if (op == "ring")
        {
            int id = 0, count = 0, mode = 4;
            float dist = 0;
            in >> id >> dist >> count >> mode;
            SpawnRing(player, id, dist, count, mode);
        }
        else if (op == "sleepers")
        {
            float dist = 60;
            std::string each;
            in >> dist >> each;
            ListSleepers(player, dist, each == "each");
        }
        else if (op == "scoutgroup")
        {
            float dist = 5;
            in >> dist;
            SpawnScoutGroup(player, dist);
        }
        else if (op == "opendoor")
            OpenSecurityDoor(player);
        else if (op == "hitenemy")
        {
            float damage = 1;
            in >> damage;
            HitEnemy(player, damage);
        }
        else if (op == "noise")
        {
            std::string kind;
            float min = 9, max = 12;
            in >> kind >> min >> max;
            MakeNoise(player, kind, min, max);
        }
        else if (op == "killall")
        {
            float dist = 60;
            in >> dist;
            KillEnemies(player, dist);
        }
        return true;
    }

    template <typename T>
    bool Hook(T target, T hook, T* original)
    {
        return MH_CreateHook(reinterpret_cast<void*>(target), reinterpret_cast<void*>(hook), reinterpret_cast<void**>(original)) == MH_OK;
    }

    bool InstallFeatureHooks()
    {
        return Hook<ButtonFunc>(app::InputMapper_GetButtonKeyMouse, hkButton<0>, &oButton[0])
            && Hook<ButtonFunc>(app::InputMapper_GetButtonKeyMouseGamepad, hkButton<1>, &oButton[1])
            && Hook<ButtonFunc>(app::InputMapper_GetButtonDownKeyMouse, hkButtonDown<0>, &oButtonDown[0])
            && Hook<ButtonFunc>(app::InputMapper_GetButtonDownKeyMouseGamepad, hkButtonDown<1>, &oButtonDown[1])
            && Hook<ButtonFunc>(app::InputMapper_GetButtonUpKeyMouse, hkButtonUp<0>, &oButtonUp[0])
            && Hook<ButtonFunc>(app::InputMapper_GetButtonUpKeyMouseGamepad, hkButtonUp<1>, &oButtonUp[1])
            && Hook<AxisFunc>(app::InputMapper_GetAxisKeyMouse, hkAxis<0>, &oAxis[0])
            && Hook<AxisFunc>(app::InputMapper_GetAxisKeyMouseGamepad, hkAxis<1>, &oAxis[1])
            && Hook(app::Weapon_CastWeaponRay, &hkCastRay, &oCastRay)
            && Hook(app::Weapon_CastWeaponRay_1, &hkCastRay1, &oCastRay1)
            && Hook(app::GlueGun_FireSingle, &hkGlueSingle, &oGlueSingle)
            && Hook(app::GlueGun_FireBurst, &hkGlueBurst, &oGlueBurst)
            && Hook(app::Dam_PlayerDamageLocal_Hitreact, &hkHitreact, &oHitreact)
            && Hook(app::DramaManager_ChangeState, &hkDramaChangeState, &oDramaChangeState)
            && Hook(app::CellSoundPlayer_Post, &hkSound, &oSound)
            && Hook(app::Interact_Timed_TriggerInteractionAction, &hkInteracted, &oInteracted)
            && Hook(app::SentryGunInstance_OnSpawn, &hkSentryPlaced, &oSentryPlaced)
            && Hook(app::SentryGunInstance_OnDespawn, &hkSentryGone, &oSentryGone)
            && Hook(app::MineDeployerInstance_OnSpawn, &hkMinePlaced, &oMinePlaced)
            && Hook(app::NoiseManager_ProcessNoise, &hkProcessNoise, &oProcessNoise);
    }
}

#include "open_door.h"
#include "globals.h"
#include "config/config.h"
#include "esp.h"
#include <helpers.h>
#include <algorithm>
#include <chrono>
#include <mutex>
#include <optional>

namespace OpenDoor
{
    KeyBind openKey;

    namespace
    {
        using Clock = std::chrono::steady_clock;
        using Status = app::eDoorStatus__Enum;
        using Interaction = app::eDoorInteractionType__Enum;

        constexpr float LOOK_DISTANCE = 10.0f;
        constexpr float NEAR_DISTANCE = 4.0f;
        // When a scan is done, the game of every player asks the host to unlock the door. That would close it again if it
        // was open by then, so wait for the slowest one.
        constexpr auto UNLOCK_TIME = std::chrono::milliseconds(1500);
        constexpr auto GIVE_UP_TIME = std::chrono::seconds(5);

        // The door that is being opened. The host's game decides about every step, so each one waits for the one before.
        struct
        {
            app::LG_SecurityDoor* door = nullptr;
            std::string name;
            Status status = Status::None;
            Clock::time_point since; // when it got this status
            bool tried = false; // to change this status
            bool unlocked = false; // by this
        } current;

        // The messages are shown by the render thread
        std::mutex messageMtx;
        std::optional<Config::Message> message;

        const app::LG_SecurityDoor_Locks__Fields& GetLocks(const app::LG_SecurityDoor* door)
        {
            return reinterpret_cast<const app::LG_SecurityDoor_Locks*>(door->fields.m_locks)->fields;
        }

        void Show(const char* key, std::vector<std::string> args = {})
        {
            std::lock_guard<std::mutex> lock(messageMtx);
            message = Config::Message{ key, std::move(args) };
        }

        // The door itself also has one, but that isn't set in a client's game before it changes for the first time
        Status GetStatus(const app::LG_SecurityDoor* door)
        {
            return GetLocks(door).m_lastStatus;
        }

        bool CanOpen(const app::LG_SecurityDoor* door)
        {
            return door && door->fields.m_locks && GetStatus(door) != Status::Open && GetStatus(door) != Status::Destroyed;
        }

        bool IsHost()
        {
            return (*app::SNet__TypeInfo)->static_fields->_IsMaster_k__BackingField;
        }

        std::string GetName(const app::LG_SecurityDoor* door)
        {
            const auto* gate = door->fields._Gate_k__BackingField;
            const auto* area = gate ? gate->fields._.m_linksTo : nullptr;
            const auto* zone = area ? area->fields.m_zone : nullptr;
            if (!zone || !zone->fields.m_navInfo)
                return "?";
            std::string name = il2cppi_to_string(app::LG_NavInfo_GetFormattedText(zone->fields.m_navInfo, app::LG_NavInfoFormat__Enum::Full_And_Number_With_Underscore, nullptr));
            std::replace(name.begin(), name.end(), '_', ' ');
            return name;
        }

        app::LG_SecurityDoor* FindDoor()
        {
            auto* camera = reinterpret_cast<app::LocalPlayerAgent*>(G::localPlayer)->fields.m_FPSCamera;
            auto* type = reinterpret_cast<app::Type*>(il2cpp_type_get_object(il2cpp_class_get_type(reinterpret_cast<Il2CppClass*>(*app::LG_SecurityDoor__TypeInfo))));
            auto* objects = app::Object_1_FindObjectsOfType(type, nullptr);
            if (!camera || !objects)
                return nullptr;

            // The game's own ray ends at enemies and items too, this one only at the level
            app::RaycastHit hit{};
            if (app::Physics_Raycast_5(app::FPSCamera_get_Position(camera, nullptr), app::FPSCamera_get_Forward(camera, nullptr), &hit, LOOK_DISTANCE, (*app::LayerManager__TypeInfo)->static_fields->MASK_DEFAULT, nullptr))
            {
                auto* lookedAt = app::RaycastHit_get_transform(reinterpret_cast<app::RaycastHit__Boxed*>(&hit), nullptr);
                auto* door = lookedAt ? reinterpret_cast<app::LG_SecurityDoor*>(app::Component_1_GetComponentInParent(reinterpret_cast<app::Component_1*>(lookedAt), type, nullptr)) : nullptr;
                if (CanOpen(door))
                    return door;
            }

            app::LG_SecurityDoor* nearest = nullptr;
            float nearestDistance = NEAR_DISTANCE;
            for (size_t i = 0; i < objects->max_length; i++)
            {
                auto* door = reinterpret_cast<app::LG_SecurityDoor*>(objects->vector[i]);
                if (!CanOpen(door))
                    continue;
                auto* transform = app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(door), nullptr);
                const float distance = app::Vector3_Distance(G::localPlayer->fields._.m_position, app::Transform_get_position(transform, nullptr), nullptr);
                if (distance < nearestDistance)
                {
                    nearest = door;
                    nearestDistance = distance;
                }
            }
            return nearest;
        }

        // What still has to be scanned for the next step
        app::ChainedPuzzleInstance* GetScan(const app::LG_SecurityDoor* door)
        {
            app::ChainedPuzzleInstance* scan = nullptr;
            switch (GetStatus(door))
            {
            case Status::Closed:
            case Status::Unlocked:
                break;
            case Status::Opening: // only doors with a checkpoint
                scan = door->fields.m_checkpointPuzzle;
                break;
            default:
                scan = GetLocks(door)._ChainedPuzzleToSolve_k__BackingField;
            }
            return ESP::IsUnityObjectAlive(scan) && !app::ChainedPuzzleInstance_get_IsSolved(scan, nullptr) ? scan : nullptr;
        }

        void FinishScan(app::ChainedPuzzleInstance* scan)
        {
            if (app::ChainedPuzzleInstance_get_IsActive(scan, nullptr))
            {
                app::ChainedPuzzleInstance_AttemptInteract(scan, app::eChainedPuzzleInteraction__Enum::Deactivate, nullptr);
                if (IsHost())
                {
                    // As if its last part was done. Only this ends the alarm.
                    app::ChainedPuzzleInstance_OnPuzzleDone(scan, app::ChainedPuzzleInstance_NRofPuzzles(scan, nullptr) - 1, nullptr);
                    return;
                }
            }
            app::ChainedPuzzleInstance_AttemptInteract(scan, app::eChainedPuzzleInteraction__Enum::Solve, nullptr);
        }

        // Asks the host's game, which doesn't check whether the player has the key or anything else
        void Interact(app::LG_SecurityDoor* door, Interaction interaction)
        {
            app::LG_Door_Sync_AttemptDoorInteraction(reinterpret_cast<app::LG_Door_Sync*>(door->fields.m_sync), interaction, 0.0f, 0.0f, {}, nullptr, nullptr);
        }

        void DoNextStep()
        {
            const bool closed = current.status == Status::Closed || current.status == Status::Unlocked;
            if (auto* scan = GetScan(current.door))
                FinishScan(scan);
            else
                Interact(current.door, closed || current.status == Status::Opening ? Interaction::Open : Interaction::Unlock);
            current.unlocked = current.unlocked || !closed;
        }

        void Start()
        {
            if (!G::inLevel || current.door)
                return;
            auto* door = FindDoor();
            if (!door)
                return Show("open_door_none");

            const std::string name = GetName(door);
            const auto* scan = GetScan(door);
            if (scan && !IsHost() && scan->fields.m_stateReplicator->fields.m_currentState.isActive && scan->fields._Data_k__BackingField->fields._TriggerAlarmOnActivate_k__BackingField)
                return Show("open_door_alarm", { name });

            Show("open_door_opening", { name });
            // Some levels wait for somebody to look at the door, and unlock another one then
            Interact(door, Interaction::Approach);
            current = {};
            current.door = door;
            current.name = name;
        }
    }

    void Open()
    {
        G::RunOnMainThread([] { Start(); });
    }

    void UpdateInput()
    {
        if (openKey.isPressed())
            Open();

        std::lock_guard<std::mutex> lock(messageMtx);
        if (message)
            Config::ShowToast(message->key, message->args);
        message.reset();
    }

    void Update()
    {
        if (!current.door)
            return;
        if (!G::inLevel || !ESP::IsUnityObjectAlive(current.door))
        {
            current = {};
            return;
        }

        const auto now = Clock::now();
        const Status status = GetStatus(current.door);
        if (status != current.status)
        {
            current.status = status;
            current.since = now;
            current.tried = false;
        }
        if (status == Status::Open)
        {
            current = {};
        }
        else if (!current.tried)
        {
            if (status == Status::Unlocked && current.unlocked && now - current.since < UNLOCK_TIME)
                return;
            current.tried = true;
            DoNextStep();
        }
        else if (now - current.since > GIVE_UP_TIME)
        {
            Show("open_door_failed", { current.name });
            current = {};
        }
    }
}

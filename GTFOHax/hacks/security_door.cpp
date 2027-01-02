#include "esp.h"
#include <helpers.h>

namespace
{
    using Status = app::eDoorStatus__Enum;
    using State = ESP::WorldSecurityDoor::State;

    const app::LG_SecurityDoor_Locks__Fields& GetLocks(const app::LG_SecurityDoor* door)
    {
        return reinterpret_cast<const app::LG_SecurityDoor_Locks*>(door->fields.m_locks)->fields;
    }

    State ReadState(const app::LG_SecurityDoor* door)
    {
        const auto& locks = GetLocks(door);
        auto* puzzle = locks._ChainedPuzzleToSolve_k__BackingField;
        const auto* gate = door->fields._Gate_k__BackingField;
        State state;
        state.status = locks.m_lastStatus;
        state.key = locks.m_gateKeyItemNeeded;
        state.generator = locks.m_powerGeneratorNeeded;
        state.bulkheadDC = locks.m_bulkheadDCNeeded;
        state.puzzle = puzzle;
        state.puzzleSolved = ESP::IsUnityObjectAlive(puzzle) && app::ChainedPuzzleInstance_get_IsSolved(puzzle, NULL);
        state.checkpoint = gate && gate->fields.IsCheckpointDoor;
        state.enemiesBehind = locks.m_hasActiveEnemyWave;
        state.language = I18N::GetCurrentLanguage();
        return state;
    }

    // Some names have markup, trailing spaces, or spaces that push the text into the next line on the door
    std::string GetPlainText(app::String* string)
    {
        std::string text;
        bool inTag = false;
        for (const char c : il2cppi_to_string(string))
        {
            if (c == '<')
                inTag = true;
            else if (c == '>')
                inTag = false;
            else if (!inTag && (c != ' ' || (!text.empty() && text.back() != ' ')))
                text += c;
        }
        text.erase(text.find_last_not_of(' ') + 1);
        return text;
    }

    std::string Format(const char* key, const std::string& value)
    {
        std::string text = I18N::T(key);
        return text.replace(text.find("%s"), 2, value);
    }

    std::string GetName(const app::LG_SecurityDoor* door)
    {
        const auto* gate = door->fields._Gate_k__BackingField;
        const auto* area = gate ? gate->fields._.m_linksTo : nullptr;
        const auto* zone = area ? area->fields.m_zone : nullptr;
        const auto* info = zone ? zone->fields.m_navInfo : nullptr;
        if (!info)
            return I18N::T("ingame_door");
        std::string name = GetPlainText(info->fields.PrefixLong);
        if (info->fields.UseNumber)
            name += " " + std::to_string(info->fields.Number);
        return Format("ingame_door_to", name);
    }

    std::string GetPuzzleText(const app::ChainedPuzzleInstance* puzzle)
    {
        const auto* data = puzzle->fields._Data_k__BackingField;
        if (!data || !data->fields._TriggerAlarmOnActivate_k__BackingField)
            return I18N::T("ingame_door_scan");
        const std::string name = GetPlainText(data->fields._PublicAlarmName_k__BackingField);
        return name.empty() ? I18N::T("ingame_door_alarm") : name;
    }

    std::string GetNeed(const app::LG_SecurityDoor* door, const State& state)
    {
        const auto& locks = GetLocks(door);
        std::string text;
        const auto add = [&text](const std::string& part) { text += (text.empty() ? "" : ", ") + part; };

        if (state.status == Status::Closed_LockedWithKeyItem && state.key)
            add(il2cppi_to_string(app::GateKeyItem_get_PublicName(locks.m_gateKeyItemNeeded, NULL)));
        else if (state.status == Status::Closed_LockedWithPowerGenerator && state.generator)
            add(Format("ingame_door_generator", il2cppi_to_string(locks.m_powerGeneratorNeeded->fields.m_itemKey)));
        else if (state.status == Status::Closed_LockedWithBulkheadDC && state.bulkheadDC)
            add(Format("ingame_door_bulkhead", il2cppi_to_string(locks.m_bulkheadDCNeeded->fields.m_itemKey)));
        else if (state.status == Status::Closed_LockedWithNoKey)
            add(I18N::T("ingame_door_locked"));

        const bool isCheckpointScanRunning = state.status == Status::Opening;
        // An event of the level can unlock a door without its scan
        const bool isUnlocked = state.status == Status::Closed || state.status == Status::Unlocked || isCheckpointScanRunning;
        if (isUnlocked)
            add(I18N::T("ingame_door_unlocked"));
        else if (state.puzzle && !state.puzzleSolved)
            add(GetPuzzleText(locks._ChainedPuzzleToSolve_k__BackingField));

        if (state.status == Status::ChainedPuzzleActivated)
            add(I18N::T("ingame_door_scanning"));
        if (state.checkpoint)
            add(I18N::T("ingame_door_checkpoint"));
        if (isCheckpointScanRunning)
            add(I18N::T("ingame_door_scanning"));
        if (state.enemiesBehind)
            add(I18N::T("ingame_door_enemies"));
        return text;
    }
}

void ESP::WorldSecurityDoor::update()
{
    if (!G::inLevel)
        return;
    if (distance < 0.0f) // doors don't move
    {
        position = app::Transform_get_position(app::Component_1_get_transform(reinterpret_cast<app::Component_1*>(door), NULL), NULL);
        position.y += 1.5f; // from the floor to the middle of the door
    }
    distance = app::Vector3_Distance(position, G::localPlayer->fields.m_goodPosition, NULL);

    const State newState = ReadState(door);
    if (!name.empty() && newState == state)
        return;
    state = newState;
    name = GetName(door);
    need = GetNeed(door, state);
}

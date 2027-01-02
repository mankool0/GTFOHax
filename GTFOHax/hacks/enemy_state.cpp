#include "hacks/enemy_state.h"
#include <algorithm>
#include <iterator>

namespace
{
    // All types of scouts in the game: normal, shadow, charger, zoomer and nightmare
    bool IsScout(uint32_t enemyDataID)
    {
        constexpr uint32_t SCOUTS[] = { 20, 40, 41, 54, 56 };
        return std::find(std::begin(SCOUTS), std::end(SCOUTS), enemyDataID) != std::end(SCOUTS);
    }
}

namespace EnemyState
{
    State Get(const app::EnemyAgent* enemy)
    {
        using Locomotion = app::ES_StateEnum__Enum;

        const auto* locomotion = enemy->fields.Locomotion;
        const auto* current = locomotion ? locomotion->fields._.m_currentState : nullptr;
        if (!current)
            return State::Unknown;

        const auto state = current->fields.m_stateEnum;
        if (state == Locomotion::Hibernate)
            return enemy->fields.IsHibernationDetecting ? State::Noticing : State::Asleep;
        // In C-foam, a sleeping enemy can't notice anything, and it goes on sleeping when it gets out
        if (state == Locomotion::StuckInGlue && locomotion->fields.StuckInGlue && locomotion->fields.StuckInGlue->fields.m_fromHibernate)
            return State::Asleep;
        if (state == Locomotion::ScoutDetection)
            return State::Feelers;
        if (state == Locomotion::ScoutScream)
            return State::Screaming;

        // Clients get the mode of an enemy late or never, so they can't tell by it what is a scout. But they know the target
        // as soon as the scout has found somebody.
        const auto* ai = enemy->fields.AI;
        const bool isCalmScout = ai && IsScout(enemy->fields.EnemyDataID) && !ai->fields._.m_target
            && ai->fields._.m_mode != app::AgentMode__Enum::Agressive;
        return isCalmScout ? State::Patrolling : State::Awake;
    }
}

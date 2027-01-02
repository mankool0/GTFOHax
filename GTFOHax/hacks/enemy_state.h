#pragma once
#include "globals.h"

// What an enemy is up to, for players who sneak
namespace EnemyState
{
    enum class State
    {
        Unknown,
        Asleep,
        Noticing,   // asleep, but it glows and wakes up if somebody moves
        Awake,
        Patrolling, // a scout that hasn't found anybody
        Feelers,    // a scout that stands still and searches with its feelers
        Screaming,  // a scout that found somebody and calls the others
    };

    // Main thread only, for a living enemy. This is the state of the game itself, on the host and on clients.
    State Get(const app::EnemyAgent* enemy);
}

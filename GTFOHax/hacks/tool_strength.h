#pragma once
#include "InputUtil.h"

// Multiplies what the player's own tools and packs do. Works in the same place as the game's boosters, and on top of them.
namespace ToolStrength
{
    struct Multiplier
    {
        KeyBindToggle toggle;
        float value = 2.0f;
    };

    extern Multiplier glue;
    extern Multiplier mines;
    extern Multiplier healing;
    extern Multiplier ammo;
    extern Multiplier regeneration;
    extern Multiplier turretSpeed;

    void AttachHooks();

    // Takes the hooks out of the game while everything is off. Call this once per frame on the game's main thread.
    void UpdateHooks();
}

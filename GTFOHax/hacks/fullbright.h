#pragma once
#include "globals.h"

// Lights the level evenly for the player's camera. All of this runs on the game's main thread.
namespace FullBright
{
    // Call this after the game collected its commands for the light volumes, which also compute the fog. Light that is
    // added here doesn't make the fog glow.
    void AddLight(app::PreLitVolume* volume, app::CommandBuffer* commands);

    // Call this once per frame after the camera rendered. Puts back what AddLight changed.
    void AfterRender(app::PreLitVolume* volume);
}

#pragma once

// Sends commands to the terminals of the level from anywhere, and shows what they answer
namespace Terminals
{
    // On the game's main thread, once per frame
    void Update();

    // When the level is gone
    void Reset();

    void RenderMenu();
}

#pragma once

// Shows the codes that the game makes the player look up, while it waits for them
namespace Codes
{
    // Finds them. Call this once per frame on the game's main thread.
    void Update(bool enabled);

    // Draws them. Call this after RenderESP, which finds out where the game's picture is.
    void Render();
}

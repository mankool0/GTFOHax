#pragma once
#include "globals.h"

// Flies the view through the level while the player's character stays where it is. The game still uses the player's own
// camera for everything else: it is only moved while it renders.
namespace FreeCam
{
    extern KeyBindToggle toggleKey; // only on while flying
    extern float speed; // in metres per second

    void UpdateInput();

    bool IsFlying();
    // Where the player sees the level from, for distances
    app::Vector3 GetViewerPosition();
    app::Vector3 GetViewerEyePosition();

    // The rest may only be used on the game's main thread. Update and Render call the game's function.
    void Update(app::FPSCamera* camera, void (*update)(app::FPSCamera*, MethodInfo*), MethodInfo* method);
    void Render(app::FPSCamera* camera, void (*prepare)(app::FPSCamera*, MethodInfo*), MethodInfo* method);
    void AfterRender(app::FPSCamera* camera);
    void Stop();
}

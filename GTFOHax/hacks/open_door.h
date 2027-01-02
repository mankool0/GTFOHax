#pragma once
#include "InputUtil.h"

// Opens a security door without what it needs
namespace OpenDoor
{
    extern KeyBind openKey;

    void UpdateInput();
    void Open(); // the one that the player looks at, or stands next to
    void Update(); // every frame, on the game's main thread
}

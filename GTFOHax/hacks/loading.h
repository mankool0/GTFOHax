#pragma once
#include "globals.h"

// Skips what the game only waits for, such as animations. Everything that really has to load still does. All of this
// runs on the game's main thread.
namespace Loading
{
    extern bool fastMenus;
    extern bool fastDrop;

    // While one exists, the game is inside a coroutine that shows a menu, and nothing it starts should take time
    class MenuStep
    {
    public:
        MenuStep();
        ~MenuStep();
        static bool IsActive();

    private:
        bool previous;
    };

    // For what a coroutine returned. Does nothing unless that is a WaitForSeconds.
    void ShortenWait(app::Object* yielded, float maxSeconds);

    // Makes the game load assets faster while it builds a level, at the cost of a lower frame rate in the elevator
    void OnGameStateChange(app::eGameStateName__Enum nextState);

    void HurryLanding(app::ElevatorRide_ElevatorEnd_d_115* landing);

    // Call these once per frame
    void HurryElevator(app::ElevatorRide* ride);
    void BuildLevel(app::LG_Factory* factory, void (*update)(app::LG_Factory*, MethodInfo*), MethodInfo* method);
}

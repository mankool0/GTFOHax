#pragma once
#include "globals.h"
#include <vector>

// Where things are in the level, as seen from the player. The game calls rooms areas or course nodes. All of this may
// only be used on the game's main thread, except for reading a Location.
namespace Rooms
{
    struct Location
    {
        bool known = false;
        bool reachable = true; // for the enemies there, if they want to get to the player
    };

    struct Room
    {
        struct Exit
        {
            int room = 0;
            bool blocked = false; // by a door that enemies neither open nor break
        };

        std::vector<Exit> exits;
    };

    // For all rooms, from one of them
    std::vector<Location> FindLocations(const std::vector<Room>& rooms, int start);

    // Follows the player
    void Update();

    Location GetLocation(const app::AIG_CourseNode* node);
}

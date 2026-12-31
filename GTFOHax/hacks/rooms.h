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
    // Whether the player is in a level and its rooms are known
    bool IsReady();

    Location GetLocation(app::AIG_CourseNode* node);
    Location GetLocation(app::pCourseNode node);
    Location GetLocation(int room);
    // Also finds the room of things that don't know it, or returns -1
    int FindRoom(const app::Vector3& position);
    // For everything that can be listed on a terminal
    Location GetLocation(app::LG_GenericTerminalItem* item);
}

#pragma once
#include "globals.h"
#include <vector>

// Where things are in the level, as seen from the player. A zone has one or more rooms, which the game calls areas or
// course nodes. All of this may only be used on the game's main thread, except for reading a Location.
namespace Rooms
{
    struct Location
    {
        static constexpr int UNREACHABLE = 1000;

        bool known = false; // the other values only mean something if this is true
        bool sameZone = false;
        int doors = 0; // on the way there, open or closed
    };

    struct Room
    {
        struct Exit
        {
            int room = 0;
            bool hasDoor = false;
        };

        const void* zone = nullptr;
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

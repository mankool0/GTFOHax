#include "rooms.h"
#include <algorithm>
#include <chrono>
#include <deque>

namespace Rooms
{
    namespace
    {
        using Clock = std::chrono::steady_clock;

        std::vector<Location> locations; // by the room's ID, empty if the player's room isn't known

        template <typename List>
        int GetCount(const List* list)
        {
            return list && list->fields._items ? (std::min)(list->fields._size, (int)list->fields._items->max_length) : 0;
        }

        const app::List_1_AIGraph_AIG_CourseNode_* GetAllNodes()
        {
            const auto* type = *app::AIG_CourseNode__TypeInfo;
            return type && type->static_fields ? type->static_fields->s_allNodes : nullptr;
        }

        std::vector<Room> ReadRooms()
        {
            const auto* nodes = GetAllNodes();
            std::vector<Room> rooms(GetCount(nodes));
            for (size_t i = 0; i < rooms.size(); i++)
            {
                const app::AIG_CourseNode* node = nodes->fields._items->vector[i];
                if (!node)
                    continue;
                rooms[i].zone = node->fields.m_zone;
                const auto* portals = node->fields.m_portals;
                for (int k = 0; k < GetCount(portals); k++)
                {
                    app::AIG_CoursePortal* portal = portals->fields._items->vector[k];
                    if (!portal || !portal->fields.m_nodeA || !portal->fields.m_nodeB)
                        continue;
                    const app::AIG_CourseNode* other = portal->fields.m_nodeA == node ? portal->fields.m_nodeB : portal->fields.m_nodeA;
                    // It's only looked up when something asks for it
                    const app::LG_Gate* gate = portal->fields.m_zoneExpander ? app::AIG_CoursePortal_get_Gate(portal, nullptr) : nullptr;
                    rooms[i].exits.push_back({ other->fields.NodeID, gate && gate->fields._SpawnedDoor_k__BackingField });
                }
            }
            return rooms;
        }
    }

    std::vector<Location> FindLocations(const std::vector<Room>& rooms, int start)
    {
        std::vector<Location> result(rooms.size());
        if (start < 0 || start >= (int)rooms.size())
            return result;
        for (size_t i = 0; i < rooms.size(); i++)
            result[i] = { true, rooms[i].zone == rooms[start].zone, Location::UNREACHABLE };

        // The rooms with the fewest doors on the way are always in front
        std::deque<std::pair<int, int>> queue = { { start, 0 } };
        result[start].doors = 0;
        while (!queue.empty())
        {
            const auto [room, doors] = queue.front();
            queue.pop_front();
            if (doors > result[room].doors)
                continue; // there was a shorter way
            for (const Room::Exit& exit : rooms[room].exits)
            {
                const int doorsThere = doors + (exit.hasDoor ? 1 : 0);
                if (exit.room < 0 || exit.room >= (int)rooms.size() || doorsThere >= result[exit.room].doors)
                    continue;
                result[exit.room].doors = doorsThere;
                if (exit.hasDoor)
                    queue.emplace_back(exit.room, doorsThere);
                else
                    queue.emplace_front(exit.room, doorsThere);
            }
        }
        return result;
    }

    void Update()
    {
        // Between two rooms, the game may go back and forth between them
        constexpr auto SETTLE_TIME = std::chrono::milliseconds(200);
        // Not everything about the level is there from the start
        constexpr auto REFRESH_TIME = std::chrono::seconds(1);

        static const app::AIG_CourseNode* current = nullptr;
        static const app::AIG_CourseNode* next = nullptr;
        static Clock::time_point nextSince, lastRefresh;

        const app::AIG_CourseNode* node = G::localPlayer ? G::localPlayer->fields.m_courseNode : nullptr;
        const Clock::time_point now = Clock::now();
        if (node != next)
        {
            next = node;
            nextSince = now;
        }
        const bool moved = current != next && (locations.empty() || now - nextSince >= SETTLE_TIME);
        if (moved)
            current = next;
        // The old room may be gone already, so nothing is done with it anymore
        if (current != next || (!moved && now - lastRefresh < REFRESH_TIME))
            return;
        lastRefresh = now;

        const auto* nodes = GetAllNodes();
        const int id = current ? current->fields.NodeID : -1;
        if (id < 0 || id >= GetCount(nodes) || nodes->fields._items->vector[id] != current)
            locations.clear(); // nowhere, or in a level that is gone
        else
            locations = FindLocations(ReadRooms(), id);
    }

    bool IsReady()
    {
        return !locations.empty();
    }

    Location GetLocation(int room)
    {
        return room >= 0 && room < (int)locations.size() ? locations[room] : Location();
    }

    int FindRoom(const app::Vector3& position)
    {
        const app::Dimension* dimension = app::Dimension_GetDimensionFromPos(position, nullptr);
        if (!dimension)
            return -1;
        // Things are often on shelves or in boxes, where nobody can walk
        for (const float distance : { 0.5f, 1.0f, 2.0f, 3.0f })
        {
            app::AIG_CourseNode* node = nullptr;
            if (app::AIG_CourseNode_TryGetCourseNode(dimension->fields._DimensionIndex_k__BackingField, position, distance, &node, nullptr) && node)
                return node->fields.NodeID;
        }
        return -1;
    }

    Location GetLocation(app::AIG_CourseNode* node)
    {
        return node ? GetLocation(node->fields.NodeID) : Location();
    }

    Location GetLocation(app::pCourseNode node)
    {
        return GetLocation((int)node.courseNodeIDPlusOne - 1);
    }

    Location GetLocation(app::LG_GenericTerminalItem* item)
    {
        return item ? GetLocation(item->fields.m_spawnNode) : Location();
    }
}

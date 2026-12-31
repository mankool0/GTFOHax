#include "rooms.h"
#include <algorithm>
#include <chrono>
#include <string_view>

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

        // Enemies break normal doors. But they don't get through security doors, and they don't look for a way through
        // any door to another zone before somebody has opened it.
        bool IsBlocked(const app::LG_Gate* gate)
        {
            const auto* door = gate ? gate->fields._SpawnedDoor_k__BackingField : nullptr;
            if (!door || gate->fields.m_isTraversable)
                return false;
            const bool isNormal = std::string_view(door->klass->_0.name) == "LG_WeakDoor";
            return !isNormal || (gate->fields._.m_isZoneSource && !gate->fields.HasBeenOpenedDuringPlay);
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
                const auto* portals = node->fields.m_portals;
                for (int k = 0; k < GetCount(portals); k++)
                {
                    app::AIG_CoursePortal* portal = portals->fields._items->vector[k];
                    if (!portal || !portal->fields.m_nodeA || !portal->fields.m_nodeB)
                        continue;
                    const app::AIG_CourseNode* other = portal->fields.m_nodeA == node ? portal->fields.m_nodeB : portal->fields.m_nodeA;
                    // It's only looked up when something asks for it
                    const app::LG_Gate* gate = portal->fields.m_zoneExpander ? app::AIG_CoursePortal_get_Gate(portal, nullptr) : nullptr;
                    rooms[i].exits.push_back({ other->fields.NodeID, IsBlocked(gate) });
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
        for (Location& location : result)
            location = { true, false };

        std::vector<int> open = { start };
        result[start].reachable = true;
        while (!open.empty())
        {
            const int room = open.back();
            open.pop_back();
            for (const Room::Exit& exit : rooms[room].exits)
            {
                if (exit.blocked || exit.room < 0 || exit.room >= (int)rooms.size() || result[exit.room].reachable)
                    continue;
                result[exit.room].reachable = true;
                open.push_back(exit.room);
            }
        }
        return result;
    }

    void Update()
    {
        // How long it takes to notice that a door was opened
        constexpr auto REFRESH_TIME = std::chrono::milliseconds(500);

        static const app::AIG_CourseNode* current = nullptr;
        static Clock::time_point lastRefresh;

        const app::AIG_CourseNode* node = G::localPlayer ? G::localPlayer->fields.m_courseNode : nullptr;
        const Clock::time_point now = Clock::now();
        if (node == current && now - lastRefresh < REFRESH_TIME)
            return;
        current = node;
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

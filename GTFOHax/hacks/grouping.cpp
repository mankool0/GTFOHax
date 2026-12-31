#include "grouping.h"
#include <algorithm>

namespace
{
    // Things leave a group later than they join it, or some would do both all the time
    constexpr float LEAVE_RADIUS = 1.25f;
    // What is on another floor is less likely to belong together
    constexpr float HEIGHT_WEIGHT = 2.0f;

    float DistanceSquared(const Grouping::Point& a, const Grouping::Point& b)
    {
        const float x = a.x - b.x, y = (a.y - b.y) * HEIGHT_WEIGHT, z = a.z - b.z;
        return x * x + y * y + z * z;
    }

    Grouping::Point GetCenter(const std::vector<Grouping::Thing>& things, const std::vector<size_t>& members)
    {
        Grouping::Point center;
        for (size_t member : members)
        {
            center.x += things[member].position.x;
            center.y += things[member].position.y;
            center.z += things[member].position.z;
        }
        const float count = (float)members.size();
        return { center.x / count, center.y / count, center.z / count };
    }
}

const std::vector<Grouping::Group*>& Grouping::Update(const std::vector<Thing>& things, float radius)
{
    frame++;
    for (auto& [number, group] : groups)
        group.members.clear();

    const float leaveDistance = radius * LEAVE_RADIUS;
    for (size_t i = 0; i < things.size(); i++)
    {
        const Thing& thing = things[i];
        Membership& membership = memberships[thing.id];
        membership.lastFrame = frame;
        // The center is the one from the last frame here
        const auto group = groups.find(membership.group);
        if (group == groups.end() || group->second.kind != thing.kind || DistanceSquared(group->second.center, thing.position) > leaveDistance * leaveDistance)
        {
            membership.group = nextGroup++;
            Group& alone = groups[membership.group];
            alone.kind = thing.kind;
            alone.center = thing.position;
        }
        groups[membership.group].members.push_back(i);
    }
    std::erase_if(memberships, [this](const auto& entry) { return entry.second.lastFrame != frame; });
    std::erase_if(groups, [](const auto& entry) { return entry.second.members.empty(); });
    for (auto& [number, group] : groups)
        group.center = GetCenter(things, group.members);

    Merge(things, radius);

    result.clear();
    for (auto& [number, group] : groups)
        result.push_back(&group);
    return result;
}

void Grouping::Merge(const std::vector<Thing>& things, float radius)
{
    struct Candidate
    {
        size_t number;
        Group* group;
        size_t kind;
        Point center;
    };
    struct Pair
    {
        size_t first, second; // indices of the candidates
        float distance;
    };
    static thread_local std::vector<Candidate> candidates;
    static thread_local std::vector<Pair> pairs;

    // More than one round is only needed after big changes
    for (bool merged = true; merged;)
    {
        merged = false;
        candidates.clear();
        for (auto& [number, group] : groups)
            candidates.push_back({ number, &group, group.kind, group.center });
        // The order in the map is random
        std::sort(candidates.begin(), candidates.end(), [](const Candidate& lhs, const Candidate& rhs) {
            return lhs.kind != rhs.kind ? lhs.kind < rhs.kind : lhs.number < rhs.number;
        });

        pairs.clear();
        const float maxDistance = 4.0f * radius * radius; // of two centers, squared
        for (size_t i = 0; i < candidates.size(); i++)
            for (size_t k = i + 1; k < candidates.size() && candidates[k].kind == candidates[i].kind; k++)
                if (const float distance = DistanceSquared(candidates[i].center, candidates[k].center); distance <= maxDistance)
                    pairs.push_back({ i, k, distance });
        std::stable_sort(pairs.begin(), pairs.end(), [](const Pair& lhs, const Pair& rhs) { return lhs.distance < rhs.distance; });

        static thread_local std::vector<size_t> members;
        for (const Pair& pair : pairs)
        {
            Candidate& first = candidates[pair.first];
            Candidate& second = candidates[pair.second];
            if (!first.group || !second.group) // already merged in this round
                continue;
            members = first.group->members;
            members.insert(members.end(), second.group->members.begin(), second.group->members.end());
            const Point center = GetCenter(things, members);
            if (std::any_of(members.begin(), members.end(), [&](size_t member) { return DistanceSquared(center, things[member].position) > radius * radius; }))
                continue;

            // The bigger one stays, so that less changes
            Candidate& kept = first.group->members.size() >= second.group->members.size() ? first : second;
            Candidate& gone = &kept == &first ? second : first;
            for (size_t member : gone.group->members)
                memberships[things[member].id].group = kept.number;
            kept.group->members = members;
            kept.group->center = center;
            groups.erase(gone.number);
            first.group = second.group = nullptr;
            merged = true;
        }
    }
}

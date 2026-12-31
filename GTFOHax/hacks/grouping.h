#pragma once
#include <cstddef>
#include <unordered_map>
#include <vector>

// Finds things that are close together. The groups only depend on where the things are, not on the camera, and they
// stay the same from frame to frame as long as possible.
class Grouping
{
public:
    struct Point
    {
        float x = 0.0f, y = 0.0f, z = 0.0f; // y is up
    };

    struct Thing
    {
        const void* id = nullptr; // recognizes it in the next frame
        size_t kind = 0;          // only things of the same kind are grouped
        Point position;
    };

    struct Group
    {
        size_t kind = 0;
        Point center;
        std::vector<size_t> members; // indices of the things

        // For whoever shows them, kept as long as the group exists
        bool collapsed = false; // shown as one
        bool expanded = false;  // shown separately again, because it's aimed at
        float aimTime = 0.0f;   // how long it has been aimed at
    };

    // radius: how far things can be from the middle of their group. Every thing is in a group, even if it's the only
    // one in it. The groups are valid until the next call, but the address of one that still exists stays the same.
    const std::vector<Group*>& Update(const std::vector<Thing>& things, float radius);

private:
    struct Membership
    {
        size_t group = 0;
        unsigned lastFrame = 0;
    };

    void Merge(const std::vector<Thing>& things, float radius);

    std::unordered_map<size_t, Group> groups; // by number, which is never used again
    std::unordered_map<const void*, Membership> memberships;
    std::vector<Group*> result;
    size_t nextGroup = 1;
    unsigned frame = 0;
};

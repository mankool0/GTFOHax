#pragma once
#include "imgui.h"
#include <unordered_map>
#include <vector>

// Decides which labels are shown, and moves them so that they don't cover each other. A label that jumps around is worse
// than one that isn't in the best place, so they stay where they are for as long as possible.
// Positions aren't on the screen, but in all directions around the player: how much is in the way of a label then doesn't
// depend on where the player looks. x is the direction to the side, and starts again at 0 after Options::fullTurn.
class LabelLayout
{
public:
    struct Options
    {
        float fullTurn = 0.0f;
        float deltaTime = 0.0f;
    };

    struct Label
    {
        const void* id = nullptr; // recognizes the label in the next frame
        ImVec2 pos;               // where it wants its top left corner to be
        ImVec2 size;
        float maxMove = 0.0f; // up or down. If there is no space, it's hidden.
        int priority = 0;
        float distance = 0.0f; // the closer one wins if the priority is the same
        bool onTop = false;    // always shown. It hides what it covers, but doesn't move it.

        // Results
        bool visible = true;
        float offset = 0.0f; // how far it's moved down, or up if negative
    };

    void Arrange(std::vector<Label>& labels, const Options& options);

    // Also if there is less than the margin between them
    static bool Overlaps(const Label& a, const Label& b, float fullTurn, float margin = 0.0f);

private:
    struct State
    {
        bool visible = false;
        float target = 0.0f; // the offset it was given
        float shown = 0.0f;  // follows the target smoothly
        float waited = 0.0f; // how long there has been a better place for it
        unsigned lastFrame = 0;
    };

    std::unordered_map<const void*, State> states;
    unsigned frame = 0;
};

#pragma once
#include "imgui.h"
#include <unordered_map>
#include <vector>

// Decides which labels are shown, and moves them so that they don't cover each other
class LabelLayout
{
public:
    enum class Overlap
    {
        Allow,
        Hide, // the less important one
        Move, // up or down, or hide it if there is no space
    };

    struct Options
    {
        Overlap overlap = Overlap::Allow;
        float maxMove = 0.0f;
        int maxLabels = 0; // 0: no limit
        ImVec2 screen;
        float deltaTime = 0.0f;
    };

    struct Label
    {
        const void* id = nullptr; // recognizes the label in the next frame
        ImVec2 pos;               // where it wants its top left corner to be
        ImVec2 size;
        int priority = 0;
        float distance = 0.0f; // the closer one wins if the priority is the same

        // Results
        bool visible = true;
        float offset = 0.0f; // how far it's moved down, or up if negative
    };

    void Arrange(std::vector<Label>& labels, const Options& options);

private:
    struct State
    {
        bool visible = false;
        bool onScreen = false;
        float target = 0.0f; // the offset it was given
        float shown = 0.0f;  // follows the target smoothly
        unsigned lastFrame = 0;
    };

    std::unordered_map<const void*, State> states;
    unsigned frame = 0;
};

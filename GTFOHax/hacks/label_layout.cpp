#include "label_layout.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
    constexpr float GAP = 1.0f;

    struct Rect
    {
        ImVec2 min, max;
    };

    Rect GetRect(const LabelLayout::Label& label, float offset)
    {
        return { ImVec2(label.pos.x, label.pos.y + offset), ImVec2(label.pos.x + label.size.x, label.pos.y + label.size.y + offset) };
    }

    // tolerance: how far they may overlap
    bool Overlaps(const Rect& a, const Rect& b, float tolerance = 0.0f)
    {
        return a.min.x + tolerance < b.max.x && b.min.x + tolerance < a.max.x && a.min.y + tolerance < b.max.y && b.min.y + tolerance < a.max.y;
    }

    bool OverlapsAny(const Rect& rect, const std::vector<Rect>& others, float tolerance = 0.0f)
    {
        return std::any_of(others.begin(), others.end(), [&](const Rect& other) { return Overlaps(rect, other, tolerance); });
    }

    // The closest free position above or below, preferring the one from the last frame
    std::optional<float> FindOffset(const LabelLayout::Label& label, const std::vector<Rect>& placed, const LabelLayout::Options& options, std::optional<float> previous)
    {
        // Only labels in the same column can be in the way
        static std::vector<Rect> column;
        column.clear();
        const Rect rect = GetRect(label, 0.0f);
        for (const Rect& other : placed)
            if (rect.min.x < other.max.x && other.min.x < rect.max.x)
                column.push_back(other);

        std::optional<float> best;
        float bestCost = 0.0f;
        auto consider = [&](float offset, float bonus)
        {
            const float cost = std::abs(offset) - bonus;
            if (std::abs(offset) > options.maxMove || (best && cost >= bestCost))
                return;
            const Rect moved = GetRect(label, offset);
            // Labels at the edge may be cut off, but they aren't moved there
            if (offset != 0.0f && (moved.min.y < 0.0f || moved.max.y > options.screen.y))
                return;
            if (OverlapsAny(moved, column))
                return;
            best = offset;
            bestCost = cost;
        };

        consider(0.0f, 0.0f);
        // Another position has to be clearly better, or labels would jump back and forth
        if (previous)
            consider(*previous, label.size.y * 0.75f);
        for (const Rect& other : column)
        {
            consider(other.min.y - GAP - rect.max.y, 0.0f);
            consider(other.max.y + GAP - rect.min.y, 0.0f);
        }
        return best;
    }
}

void LabelLayout::Arrange(std::vector<Label>& labels, const Options& options)
{
    frame++;

    struct Candidate
    {
        Label* label;
        State* state;
        bool wasKnown;
        bool wasVisible;
        int priority;
        float distance;
    };
    static std::vector<Candidate> order;
    order.clear();
    for (Label& label : labels)
    {
        State& state = states[label.id];
        const bool wasKnown = state.lastFrame == frame - 1;
        const bool wasVisible = wasKnown && state.visible;
        state.lastFrame = frame;
        // Two labels that are almost equally important or far away shouldn't take turns
        order.push_back({ &label, &state, wasKnown, wasVisible, label.priority + (wasVisible ? 3 : 0), label.distance * (wasVisible ? 0.9f : 1.0f) });
    }
    std::stable_sort(order.begin(), order.end(), [](const Candidate& lhs, const Candidate& rhs) {
        return lhs.priority != rhs.priority ? lhs.priority > rhs.priority : lhs.distance < rhs.distance;
    });

    static std::vector<Rect> placed;
    placed.clear();
    int count = 0;
    for (const Candidate& candidate : order)
    {
        Label& label = *candidate.label;
        State& state = *candidate.state;
        std::optional<float> offset = 0.0f;
        // What is off screen doesn't take anything away from the others. At the edge, the others would appear and
        // disappear all the time, so it has to be clearly off screen.
        const float margin = candidate.wasKnown && state.onScreen ? 40.0f : 0.0f;
        const Rect screen = { ImVec2(-margin, -margin), ImVec2(options.screen.x + margin, options.screen.y + margin) };
        const bool onScreen = state.onScreen = Overlaps(GetRect(label, 0.0f), screen);
        if (onScreen)
        {
            if (options.maxLabels > 0 && count >= options.maxLabels)
                offset.reset();
            else if (options.overlap == Overlap::Move)
                offset = FindOffset(label, placed, options, candidate.wasVisible ? std::optional(state.target) : std::nullopt);
            else if (options.overlap == Overlap::Hide && OverlapsAny(GetRect(label, 0.0f), placed, candidate.wasVisible ? 3.0f : 0.0f))
                offset.reset();
        }

        label.visible = state.visible = offset.has_value();
        if (!offset)
            continue;
        if (onScreen)
        {
            placed.push_back(GetRect(label, *offset));
            count++;
        }
        state.target = *offset;
        if (candidate.wasVisible)
            state.shown += (state.target - state.shown) * (1.0f - std::exp(-options.deltaTime / 0.06f));
        else
            state.shown = state.target;
        if (std::abs(state.target - state.shown) < 0.5f)
            state.shown = state.target;
        label.offset = std::round(state.shown);
    }

    std::erase_if(states, [this](const auto& entry) { return entry.second.lastFrame != frame; });
}

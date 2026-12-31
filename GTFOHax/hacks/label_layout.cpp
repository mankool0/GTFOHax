#include "label_layout.h"
#include <algorithm>
#include <cmath>
#include <optional>

namespace
{
    constexpr float GAP = 1.0f;
    constexpr float STAY_TIME = 0.6f;   // how long a better place has to be free before a label moves there
    constexpr float APPEAR_TIME = 0.3f; // the same for one that is hidden
    constexpr float MOVE_TIME = 0.1f;

    struct Rect
    {
        ImVec2 min, max;
    };

    Rect GetRect(const LabelLayout::Label& label, float offset)
    {
        return { ImVec2(label.pos.x, label.pos.y + offset), ImVec2(label.pos.x + label.size.x, label.pos.y + label.size.y + offset) };
    }

    bool Overlaps(const Rect& a, const Rect& b)
    {
        return a.min.x < b.max.x && b.min.x < a.max.x && a.min.y < b.max.y && b.min.y < a.max.y;
    }

    bool OverlapsAny(const Rect& rect, const std::vector<Rect>& others)
    {
        return std::any_of(others.begin(), others.end(), [&](const Rect& other) { return Overlaps(rect, other); });
    }

    // Whether it can stay there. It may cover a bit of the others: they move all the time, and then it would too.
    bool CanStay(const LabelLayout::Label& label, float offset, const std::vector<Rect>& placed, const LabelLayout::Options& options)
    {
        const float tolerance = label.size.y * 0.3f;
        Rect rect = GetRect(label, offset);
        if (std::abs(offset) > options.maxMove || (offset != 0.0f && (rect.min.y < -tolerance || rect.max.y > options.screen.y + tolerance)))
            return false;
        rect = { ImVec2(rect.min.x + tolerance, rect.min.y + tolerance), ImVec2(rect.max.x - tolerance, rect.max.y - tolerance) };
        return !OverlapsAny(rect, placed);
    }

    // The closest free position above or below
    std::optional<float> FindOffset(const LabelLayout::Label& label, const std::vector<Rect>& placed, const LabelLayout::Options& options)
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
        auto consider = [&](float offset)
        {
            const float cost = std::abs(offset);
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

        consider(0.0f);
        for (const Rect& other : column)
        {
            consider(other.min.y - GAP - rect.max.y);
            consider(other.max.y + GAP - rect.min.y);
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
        bool onTop;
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
        // Two labels that are almost equally far away shouldn't take turns
        order.push_back({ &label, &state, wasKnown, wasVisible, label.onTop, label.priority, label.distance * (wasVisible ? 0.9f : 1.0f) });
    }
    std::stable_sort(order.begin(), order.end(), [](const Candidate& lhs, const Candidate& rhs) {
        if (lhs.onTop != rhs.onTop)
            return lhs.onTop;
        return lhs.priority != rhs.priority ? lhs.priority > rhs.priority : lhs.distance < rhs.distance;
    });

    static std::vector<Rect> placed;   // labels that the others have to avoid
    static std::vector<Rect> reserved; // also the ones on top: nothing moves there, but what is there stays
    placed.clear();
    reserved.clear();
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
        if (candidate.onTop)
        {
            offset = candidate.wasVisible ? state.target : 0.0f;
        }
        else if (onScreen)
        {
            offset = FindOffset(label, reserved, options);
            if (candidate.wasVisible && CanStay(label, state.target, placed, options))
            {
                const bool isBetter = offset && std::abs(*offset) + label.size.y * 0.5f < std::abs(state.target);
                state.waited = isBetter ? state.waited + options.deltaTime : 0.0f;
                if (state.waited < STAY_TIME)
                    offset = state.target;
            }
            else if (candidate.wasKnown && !candidate.wasVisible)
            {
                state.waited = offset ? state.waited + options.deltaTime : 0.0f;
                if (state.waited < APPEAR_TIME)
                    offset.reset();
            }
        }

        label.visible = state.visible = offset.has_value();
        if (!offset)
            continue;
        if (state.target != *offset || !candidate.wasVisible)
            state.waited = 0.0f;
        if (onScreen)
        {
            reserved.push_back(GetRect(label, *offset));
            if (!candidate.onTop)
                placed.push_back(reserved.back());
        }
        state.target = *offset;
        if (candidate.wasVisible)
            state.shown += (state.target - state.shown) * (1.0f - std::exp(-options.deltaTime / MOVE_TIME));
        else
            state.shown = state.target;
        if (std::abs(state.target - state.shown) < 0.5f)
            state.shown = state.target;
        label.offset = std::round(state.shown);
    }

    for (const Candidate& top : order)
        for (const Candidate& other : order)
            if (top.onTop && !other.onTop && Overlaps(GetRect(*top.label, top.label->offset), GetRect(*other.label, other.label->offset)))
                other.label->visible = false; // it still has its place

    std::erase_if(states, [this](const auto& entry) { return entry.second.lastFrame != frame; });
}

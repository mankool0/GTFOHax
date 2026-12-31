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
        float x, halfWidth; // the middle
        float top, bottom;
    };

    Rect GetRect(const LabelLayout::Label& label, float offset)
    {
        return { label.pos.x + label.size.x / 2.0f, label.size.x / 2.0f, label.pos.y + offset, label.pos.y + label.size.y + offset };
    }

    bool SharesColumn(const Rect& a, const Rect& b, float fullTurn)
    {
        float distance = std::abs(a.x - b.x);
        if (distance > fullTurn / 2.0f)
            distance = std::abs(fullTurn - distance);
        return distance < a.halfWidth + b.halfWidth;
    }

    bool Overlaps(const Rect& a, const Rect& b, float fullTurn)
    {
        return a.top < b.bottom && b.top < a.bottom && SharesColumn(a, b, fullTurn);
    }

    bool OverlapsAny(const Rect& rect, const std::vector<Rect>& others, float fullTurn)
    {
        return std::any_of(others.begin(), others.end(), [&](const Rect& other) { return Overlaps(rect, other, fullTurn); });
    }

    // Whether it can stay there. It may cover a bit of the others: they move all the time, and then it would too.
    bool CanStay(const LabelLayout::Label& label, float offset, const std::vector<Rect>& placed, const LabelLayout::Options& options)
    {
        const float tolerance = label.size.y * 0.3f;
        if (std::abs(offset) > label.maxMove)
            return false;
        Rect rect = GetRect(label, offset);
        rect.halfWidth -= tolerance;
        rect.top += tolerance;
        rect.bottom -= tolerance;
        return !OverlapsAny(rect, placed, options.fullTurn);
    }

    // The closest free position above or below
    std::optional<float> FindOffset(const LabelLayout::Label& label, const std::vector<Rect>& placed, const LabelLayout::Options& options)
    {
        // Only labels in the same column can be in the way
        static std::vector<Rect> column;
        column.clear();
        const Rect rect = GetRect(label, 0.0f);
        for (const Rect& other : placed)
            if (SharesColumn(rect, other, options.fullTurn))
                column.push_back(other);

        std::optional<float> best;
        float bestCost = 0.0f;
        auto consider = [&](float offset)
        {
            const float cost = std::abs(offset);
            if (std::abs(offset) > label.maxMove || (best && cost >= bestCost))
                return;
            if (OverlapsAny(GetRect(label, offset), column, options.fullTurn))
                return;
            best = offset;
            bestCost = cost;
        };

        consider(0.0f);
        for (const Rect& other : column)
        {
            consider(other.top - GAP - rect.bottom);
            consider(other.bottom + GAP - rect.top);
        }
        return best;
    }
}

bool LabelLayout::Overlaps(const Label& a, const Label& b, float fullTurn, float margin)
{
    Rect rect = GetRect(a, 0.0f);
    rect.halfWidth += margin;
    rect.top -= margin;
    rect.bottom += margin;
    return ::Overlaps(rect, GetRect(b, 0.0f), fullTurn);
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
        if (candidate.onTop)
        {
            offset = candidate.wasVisible ? state.target : 0.0f;
        }
        else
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
        reserved.push_back(GetRect(label, *offset));
        if (!candidate.onTop)
            placed.push_back(reserved.back());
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
            if (top.onTop && !other.onTop && ::Overlaps(GetRect(*top.label, top.label->offset), GetRect(*other.label, other.label->offset), options.fullTurn))
                other.label->visible = false; // it still has its place

    std::erase_if(states, [this](const auto& entry) { return entry.second.lastFrame != frame; });
}

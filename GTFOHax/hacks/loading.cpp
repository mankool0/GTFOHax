#include "loading.h"
#include <algorithm>
#include <chrono>
#include <optional>

namespace Loading
{
    bool fastMenus = false;
    bool fastDrop = false;

    namespace
    {
        using Clock = std::chrono::steady_clock;

        // The menu of the mod should still react while a level is built
        constexpr auto MAX_BUILD_TIME = std::chrono::milliseconds(100);

        constexpr float LANDING_SECONDS = 1.0f;

        bool inMenuStep = false;

        // Only while it's raised
        std::optional<app::ThreadPriority__Enum> originalPriority;

        bool TakesFullFrame(app::LG_FactoryJob* job)
        {
            const auto& takeFullFrame = job->klass->vtable.TakeFullFrame;
            return reinterpret_cast<bool (*)(app::LG_FactoryJob*, const MethodInfo*)>(takeFullFrame.methodPtr)(job, takeFullFrame.method);
        }
    }

    MenuStep::MenuStep() : previous(inMenuStep)
    {
        inMenuStep = true;
    }

    MenuStep::~MenuStep()
    {
        inMenuStep = previous;
    }

    bool MenuStep::IsActive()
    {
        return inMenuStep;
    }

    void ShortenWait(app::Object* yielded, float maxSeconds)
    {
        if (!yielded || reinterpret_cast<void*>(yielded->klass) != reinterpret_cast<void*>(*app::WaitForSeconds__TypeInfo))
            return;
        float& seconds = reinterpret_cast<app::WaitForSeconds*>(yielded)->fields.m_Seconds;
        seconds = (std::min)(seconds, maxSeconds);
    }

    // Unity finishes assets that were loaded in the background for a few milliseconds per frame, and this decides how many.
    // For most levels, that is what takes the longest.
    void OnGameStateChange(app::eGameStateName__Enum nextState)
    {
        using Priority = app::ThreadPriority__Enum;
        static const auto get = reinterpret_cast<Priority (*)()>(il2cpp_resolve_icall("UnityEngine.Application::get_backgroundLoadingPriority"));
        static const auto set = reinterpret_cast<void (*)(Priority)>(il2cpp_resolve_icall("UnityEngine.Application::set_backgroundLoadingPriority"));
        if (!get || !set)
            return;

        const bool raise = fastDrop && nextState == app::eGameStateName__Enum::Generating;
        if (raise && !originalPriority)
        {
            originalPriority = get();
            set(Priority::High);
        }
        else if (!raise && originalPriority)
        {
            set(*originalPriority);
            originalPriority.reset();
        }
    }

    // It gets slower and slower on the way down, even with m_fastElevator
    void HurryLanding(app::ElevatorRide_ElevatorEnd_d_115* landing)
    {
        auto& fields = landing->fields;
        if (fields.__1__state != 1) // the values are only there after the first step
            return;

        // The game moves it to the side one step too late. At a low speed nobody notices that, but at this one the
        // elevator and its cargo would stand in the wrong place.
        if (fields._disRemain_5__4 <= 0.0f)
        {
            auto* cage = reinterpret_cast<app::Component_1*>(fields.__4__this->fields.m_elevatorCage);
            app::Transform_set_position(app::Component_1_get_transform(cage, nullptr), fields._endPos_5__2, nullptr);
            return;
        }

        const float speed = fields._disRemainStart_5__5 / LANDING_SECONDS;
        fields._entryVel_5__6 = (std::max)(fields._entryVel_5__6, speed);
        fields._velMin_5__7 = (std::max)(fields._velMin_5__7, speed);
    }

    void HurryElevator(app::ElevatorRide* ride)
    {
        const auto* statics = (*app::ElevatorRide__TypeInfo)->static_fields;

        // The game only starts to build the level when the players are strapped in. Holding the skip key does the same.
        if (statics->m_isInPrereleaseSequence)
        {
            app::ElevatorRide_SkipPreReleaseSequence(nullptr);
            return;
        }

        if (ride->fields.m_currentState != app::ElevatorRideState__Enum::Middle)
            return;

        // The developers' own switch for a short landing. It has to be set after the start of the ride, because that
        // resets it, and would also make the elevator 50 times faster each time.
        ride->fields.m_fastElevator = true;

        // Otherwise it goes on for 10 seconds even if the level is done
        ride->fields.m_stateTimer = (std::max)(ride->fields.m_stateTimer, statics->_MinTimeLooping_k__BackingField + 1.0f);
    }

    // The game stops building after 25 ms in each frame, and then has to draw one before it goes on
    void BuildLevel(app::LG_Factory* factory, void (*update)(app::LG_Factory*, MethodInfo*), MethodInfo* method)
    {
        const auto end = Clock::now() + MAX_BUILD_TIME;
        update(factory, method);
        while (fastDrop && Clock::now() < end)
        {
            auto* job = factory->fields.m_currentJob;
            const int batch = factory->fields.m_batchStep;
            if (!job || TakesFullFrame(job))
                return;

            update(factory, method);

            // If it's still the same job, it may be waiting for something that only happens between frames. The next
            // batch may also need what this one did to have taken effect.
            if (factory->fields.m_currentJob == job || factory->fields.m_batchStep != batch)
                return;
        }
    }
}

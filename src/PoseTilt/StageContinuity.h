#pragma once
#include "PositionStability.h"
namespace stageContinuity
{
    enum class Action
    {
        None,
        HardAlignment,
        Continue,
        Defer
    };
    inline Action Decide(bool hard, bool stage, bool active, int mode, bool suppressed, bool conflict, bool sameHead, bool tracking, positionStability::Phase phase)
    {
        if (hard)
            return Action::HardAlignment;  // Full recovery/POV/relocation wins over a stage notice.
        if (!stage)
            return Action::None;
        const bool running = phase == positionStability::Phase::Running || phase == positionStability::Phase::Observing;
        return active && mode == 0 && !suppressed && !conflict && sameHead && tracking && running ? Action::Continue : Action::Defer;
    }
}

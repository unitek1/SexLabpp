#pragma once
#include "EyeMath.h"
namespace eyeTranslation
{
    struct Translation
    {
        tilt::V parentDelta{}, worldDelta{};
        bool applied{};
    };
    inline Translation Select(bool enabled, bool available, eyeMath::Result result, const eyeMath::Plan& plan)
    {
        if (enabled && available && result == eyeMath::Result::Apply)
            return { plan.parentDelta, plan.worldDelta, true };
        return {};
    }
}

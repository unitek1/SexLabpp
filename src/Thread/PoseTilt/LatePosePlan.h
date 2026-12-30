#pragma once
#include "RotationSafety.h"
#include "ViewFrameMath.h"
namespace latePose
{
    inline bool Plan(tilt::M currentHead, tilt::M calibration, tilt::M turn, tilt::M currentRoom, tilt::Q previous, bool starting, float dt, float smoothing, float deadzone, float maximum, tilt::Q& out)
    {
        constexpr float radians = .01745329251994f;
        if (!rotationSafety::rotation(currentHead) || !rotationSafety::rotation(calibration) || !rotationSafety::rotation(turn) || !rotationSafety::rotation(currentRoom) || !rotationSafety::quaternionValid(previous) || !std::isfinite(dt) || dt < 0)
            return false;
        const auto desired = viewFrame::Desired(rotationSafety::clean(currentHead), calibration, turn);
        const auto correction = viewFrame::Correction(desired, rotationSafety::clean(currentRoom));
        if (!rotationSafety::rotation(correction))
            return false;
        auto target = tilt::quaternion(correction);
        const float rawDegrees = tilt::angle(target) / radians;
        target = rawDegrees < deadzone ? tilt::Q{} : tilt::limited(target, maximum * radians);
        const float alpha = smoothing <= 0 ? 1.f : 1.f - std::exp(-dt / smoothing);
        // A fresh activation starts from the unmodified room, even after a POV switch.
        out = tilt::slerp(starting ? tilt::Q{} : previous, target, alpha);
        return rotationSafety::quaternionValid(out);
    }
}

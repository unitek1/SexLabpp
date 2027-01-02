#pragma once
#include "TiltMath.h"

namespace Thread::HeadCamera
{
    // Smooth only the animation. Keep physical headset rotation unfiltered.
    inline tilt::Q SmoothPose(tilt::Q current, tilt::Q target, float dt)
    {
        const float remaining = tilt::angle(glm::conjugate(current) * target);
        const float step = 1.57f * dt;
        if (remaining <= step) return target;
        return glm::normalize(glm::slerp(current, target, step / remaining));
    }

    // Limit only the avatar's neck turn. The view always retains full HMD motion.
    inline tilt::M HeadTurn(tilt::M basis, tilt::M tracking)
    {
        using namespace tilt;
        const auto q = quaternion(tracking);
        const float radians = angle(q);
        // Fade the neck back to neutral near 180 degrees, where the shortest axis flips.
        constexpr float limit = glm::radians(80.f);
        const float arc = std::clamp(glm::radians(180.f) - radians, 0.f, limit);
        const auto turn = radians <= limit ? tracking :
            matrix(glm::slerp(Q{1.f,0.f,0.f,0.f}, q, arc / radians));
        return basis * turn * transpose(basis);
    }

    // Rotate the room to the animated basis and move the HMD pivot to the eye center.
    inline bool Plan(tilt::T room, tilt::T local, tilt::T hmd, tilt::M desired, tilt::V eye, tilt::V& pivot, tilt::T& write)
    {
        using namespace tilt;
        if (!rotationSafety::transform(room) || !rotationSafety::transform(local) ||
            !rotationSafety::transform(hmd) || !rotationSafety::rotation(desired))
            return false;
        pivot = inversePoint(room, hmd.pos);
        const auto correction = transpose(room.rot) * desired;
        if (!rotationSafety::finite(pivot) || !rotationSafety::rotation(correction))
            return false;
        write = rotationSafety::stableAround(local, pivot, correction);
        const auto parentInverse = local.rot * transpose(room.rot);
        write.pos += parentInverse * (eye - hmd.pos) * (local.scale / room.scale);
        return rotationSafety::transform(write);
    }
}

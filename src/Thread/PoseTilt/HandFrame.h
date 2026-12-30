#pragma once
#include "RotationSafety.h"

namespace handFrame
{
    using namespace tilt;

    // VRIK adds world height after the wand transform. Rotate that displacement
    // once, fading in only as the tracking up vector becomes inverted.
    template <class GetHeight>
    inline V HeightDelta(Q correction, GetHeight getHeight)
    {
        if (!rotationSafety::quaternionValid(correction))
            return {};
        const auto up = matrix(correction) * V{0, 0, 1};
        const float t = std::clamp((-up.z - .3f) / .55f, 0.f, 1.f);
        if (t == 0.f)
            return {};
        const float height = getHeight();
        if (!std::isfinite(height) || std::abs(height) > 32.f)
            return {};
        return (up - V{0, 0, 1}) * (height * t * t * (3.f - 2.f * t));
    }

    // Express a camera-relative target in the wand's own parent space.
    inline bool Plan(T parent, T local, V hmd, V eyeDelta, Q correction, T& result, V heightDelta = {})
    {
        if (!rotationSafety::transform(parent) || !rotationSafety::transform(local) ||
            !rotationSafety::finite(hmd) || !rotationSafety::finite(eyeDelta) ||
            !rotationSafety::finite(heightDelta) || dot(heightDelta, heightDelta) > 64.01f * 64.01f ||
            dot(eyeDelta, eyeDelta) > 32.f * 32.f || !rotationSafety::quaternionValid(correction))
            return false;
        const auto r = rotationSafety::clean(parent.rot);
        const auto inverse = transpose(r);
        const auto pivot = inverse * (hmd - parent.pos) * (1.f / parent.scale);
        const auto turn = inverse * matrix(correction) * r;
        result = local;
        result.rot = rotationSafety::clean(turn * local.rot);
        result.pos = pivot + turn * (local.pos - pivot) + inverse * (eyeDelta + heightDelta) * (1.f / parent.scale);
        return rotationSafety::transform(result);
    }

    inline bool Restore(T& current, const T& original, const T& applied)
    {
        bool changed = false;
        if (approxEqual(current.pos, applied.pos)) {
            current.pos = original.pos;
            changed = true;
        }
        if (approxEqual(current.rot, applied.rot)) {
            current.rot = original.rot;
            changed = true;
        }
        return changed;
    }
}

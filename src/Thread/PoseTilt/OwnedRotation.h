#pragma once
#include "RotationSafety.h"
namespace ownedRotation
{
    enum class Result
    {
        None,
        Ready,
        InvalidInput,
        ForeignRotation,
        InvalidCandidate,
        ForeignTranslation
    };
    class Write
    {
        bool pending = false;
        tilt::T before{}, written{};
        tilt::V pivot{}, eyeOffset{}, previousTracking{};
        bool haveTracking = false;

      public:
        bool Pending() const { return pending; }
        bool Arm(tilt::T base, tilt::T applied, tilt::V center, tilt::V positionOffset = {})
        {
            if (pending || !rotationSafety::transform(base) || !rotationSafety::transform(applied) || !rotationSafety::finite(center) || !rotationSafety::finite(positionOffset))
                return false;
            before = base;
            written = applied;
            pivot = center;
            eyeOffset = positionOffset;
            haveTracking = false;
            pending = true;
            return true;
        }
        Result PlanTracked(const tilt::T& current, tilt::V livePivot, tilt::T& candidate)
        {
            if (!pending)
                return Result::None;
            if (!rotationSafety::transform(current) || !rotationSafety::finite(livePivot))
                return Result::InvalidInput;

            // Tracking can reset XY to the negative pivot one callback late.
            const auto resetDelta = [&](tilt::V p) { return current.pos - tilt::V{ -p.x, -p.y, 0 }; };
            const auto squared = [](tilt::V v) { return tilt::dot(v, v); };
            const auto resetAt = [&](tilt::V p) { return std::sqrt(squared(resetDelta(p))) <= .1f; };
            const bool freshReset = resetAt(livePivot) || (haveTracking && resetAt(previousTracking));
            previousTracking = livePivot;
            haveTracking = true;

            if (!tilt::approxEqual(current.scale, written.scale))
                return Result::ForeignTranslation;
            const bool intact = tilt::approxEqual(current.pos, written.pos);
            const float resetError = squared(resetDelta(pivot));
            const bool nearWrite = squared(current.pos - written.pos) <= .01f;
            const bool nearOriginal = squared(current.pos - before.pos) <= .01f;
            if (!freshReset && !nearWrite && !nearOriginal && resetError > .01f)
                return Result::ForeignTranslation;

            // Never undo a translation twice or replace an unrelated rotation.
            const bool reset = resetError <= .1f * .1f && squared(written.pos - before.pos) > 1.f;
            if (!nearWrite || (!intact && (freshReset || tilt::approxEqual(current.pos, before.pos)))) {
                if (!tilt::approxEqual(current.rot, written.rot) && !tilt::approxEqual(current.rot, before.rot))
                    return Result::ForeignRotation;
                candidate = current;
                candidate.rot = before.rot;
                return Result::Ready;
            }
            if (reset && tilt::approxEqual(current.rot, before.rot)) {
                candidate = current;
                return Result::Ready;
            }
            if (!tilt::approxEqual(current.rot, written.rot))
                return Result::ForeignRotation;
            if (reset) {
                candidate = current;
                candidate.rot = before.rot;
            } else {
                candidate = tilt::removeOwned(current, before, livePivot);
                candidate.pos = candidate.pos - eyeOffset;
            }
            return rotationSafety::transform(candidate) ? Result::Ready : Result::InvalidCandidate;
        }
        void Commit() { pending = false; }
        // Only when a load boundary or a replaced RoomNode retires the old context.
        void Discard() { pending = false; }
    };
}

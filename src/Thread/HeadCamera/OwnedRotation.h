#pragma once
#include "TiltMath.h"
namespace ownedRotation
{
    enum class Result { None, Ready, InvalidInput, ForeignRotation, InvalidCandidate, ForeignTranslation };
    class Write
    {
        bool pending = false;
        tilt::T before{}, written{};
        tilt::V pivot{}, previousTracking{};
        bool haveTracking = false;

      public:
        bool Pending() const { return pending; }
        bool Arm(tilt::T base, tilt::T applied, tilt::V center)
        {
            if (pending || !rotationSafety::transform(base) || !rotationSafety::transform(applied) || !rotationSafety::finite(center))
                return false;
            before = base;
            written = applied;
            pivot = center;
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
            const auto resetAt = [&](tilt::V p) {
                return glm::length(current.pos - tilt::V{ -p.x, -p.y, 0 }) <= .1f;
            };
            const bool freshReset = resetAt(livePivot) || (haveTracking && resetAt(previousTracking));
            previousTracking = livePivot;
            haveTracking = true;

            if (!tilt::approxEqual(current.scale, written.scale))
                return Result::ForeignTranslation;
            if (!tilt::approxEqual(current.rot, written.rot) && !tilt::approxEqual(current.rot, before.rot))
                return Result::ForeignRotation;

            // A later headset sample must never change the inverse of our old write.
            // Preserve a tracking reset even when it arrived before the rotation reset.
            candidate = current;
            if (tilt::approxEqual(current.pos, written.pos))
                candidate.pos = before.pos;
            else if (!freshReset && !resetAt(pivot) && !tilt::approxEqual(current.pos, before.pos))
                return Result::ForeignTranslation;
            candidate.rot = before.rot;
            return rotationSafety::transform(candidate) ? Result::Ready : Result::InvalidCandidate;
        }
        void Commit() { pending = false; }
        // Only when a load boundary or a replaced RoomNode retires the old context.
        void Discard() { pending = false; }
    };
}

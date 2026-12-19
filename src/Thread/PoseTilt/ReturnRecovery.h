#pragma once
#include "EyeMath.h"
namespace returnRecovery
{
    constexpr bool FirstPerson(int mode) { return mode == 0 || mode == 1; }

    class State
    {
        int previous = -1;
        bool bridge = false;

      public:
        void Reset()
        {
            previous = -1;
            bridge = false;
        }
        bool Mode(bool session, int mode)
        {
            if (!session) {
                Reset();
                return false;
            }
            const bool entered = previous == 2 && FirstPerson(mode);
            if (entered)
                bridge = true;
            if (!FirstPerson(mode))
                bridge = false;
            previous = mode;
            return entered;
        }
        void ManualRetry(int mode)
        {
            if (FirstPerson(mode))
                bridge = true;
        }
        bool CanBridge(tilt::V hmd, tilt::V head, float limit) const
        {
            if (!bridge || !rotationSafety::finite(hmd) || !rotationSafety::finite(head))
                return false;
            const auto d = hmd - head;
            return tilt::dot(d, d) <= limit * limit;
        }
    };
}

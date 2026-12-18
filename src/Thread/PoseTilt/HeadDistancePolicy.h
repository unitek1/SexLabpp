#pragma once
#include <cmath>
namespace headDistance
{
    class State
    {
        bool hidden = false;

      public:
        void Reset() { hidden = false; }
        bool Hidden() const { return hidden; }
        bool Update(bool eligible, double distance, double threshold, double hysteresis)
        {
            if (!eligible || !std::isfinite(distance) || distance < 0 || !std::isfinite(threshold) || threshold <= 0 || threshold > 10000) {
                Reset();
                return false;
            }
            if (!std::isfinite(hysteresis) || hysteresis < 0 || hysteresis > 16)
                hysteresis = 0;
            hidden = hidden ? distance <= threshold + hysteresis : distance <= threshold;
            return hidden;
        }
    };
}

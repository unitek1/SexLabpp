#pragma once
#include "TiltMath.h"
#include <array>
namespace gestureHistory
{
    struct Sample
    {
        double time{};
        tilt::M room{}, hmd{};
        tilt::V left{}, right{}, headset{};  // Current local-chain positions in Room coordinates.
    };
    // Fixed numeric ring: no heap allocation or string work in the sampling path.
    template <std::size_t Capacity = 256>
    class History
    {
        std::array<Sample, Capacity> samples{};
        std::size_t count{}, next{};

      public:
        void Clear() { count = next = 0; }
        void Push(const Sample& s)
        {
            if (!std::isfinite(s.time))
                return;
            if (count && s.time < samples[(next + Capacity - 1) % Capacity].time)
                Clear();
            samples[next] = s;
            next = (next + 1) % Capacity;
            count = std::min(count + 1, Capacity);
        }
        const Sample* AtOrBefore(double time) const
        {
            for (std::size_t i = 0; i < count; ++i) {
                const auto& s = samples[(next + Capacity - 1 - i) % Capacity];
                if (s.time <= time)
                    return &s;
            }
            return nullptr;
        }
    };
}

// Standalone math regression test. Compile with a C++20 compiler.
#include <cassert>
#include <numbers>
#include "../src/Thread/PoseTilt/LatePosePlan.h"

int main()
{
    constexpr float rad = std::numbers::pi_v<float> / 180.f;
    for (float fps : {72.f, 90.f, 120.f}) {
        for (float angle : {5.f, 45.f, 90.f, 179.f, 180.f}) {
            for (float limit : {0.f, 45.f, 180.f}) {
                const float half = angle * rad / 2;
                const auto head = tilt::matrix({std::cos(half), std::sin(half), 0, 0});
                const float target = angle < 8 ? 0.f : std::min(angle, limit);
                tilt::Q q{0, 0, 1, 0};
                for (int frame = 0; frame < static_cast<int>(fps * 2); ++frame) {
                    assert(latePose::Plan(head, {}, {}, {}, q, frame == 0, 1 / fps, .25f, 8, limit, q));
                    const auto expected = target * (1 - std::exp(-(frame + 1) / (.25f * fps)));
                    assert(std::abs(tilt::angle(q) / rad - expected) < .07f);
                }
                assert(latePose::Plan(head, {}, {}, {}, q, true, 1 / fps, 0, 8, limit, q));
                assert(std::abs(tilt::angle(q) / rad - target) < .01f);
            }
        }
    }
}

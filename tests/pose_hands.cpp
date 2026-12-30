#include <cassert>
#include <limits>
#include "../src/Thread/PoseTilt/HandFrame.h"

int main()
{
    using namespace tilt;
    const auto deltaFor = [](Q q, float height) {
        return handFrame::HeightDelta(q, [height] { return height; });
    };
    int calls = 0;
    handFrame::HeightDelta(Q{}, [&] { ++calls; return 18.f; });
    assert(calls == 0);
    const Q inverted{0,1,0,0};
    assert(approxEqual(deltaFor(inverted, 18), V{0,0,-36}));
    assert(approxEqual(deltaFor(inverted, -18), V{0,0,36}));
    assert(approxEqual(deltaFor(unit(Q{1,1,0,0}), 18), V{}));
    assert(approxEqual(deltaFor(Q{0,0,0,1}, 18), V{}));
    assert(approxEqual(deltaFor(inverted, 33), V{}));
    assert(approxEqual(deltaFor(inverted, std::numeric_limits<float>::quiet_NaN()), V{}));
    const V hmd{90, -4, 77}, eye{1, 2, -3};
    for (float scale : {.75f, 1.f, 2.f}) {
        T parent{matrix(unit(Q{1, 2, 3, 4})), {80, -10, 5}, scale};
        for (float side : {-1.f, 1.f}) {
            const T local{matrix(unit(Q{1, 0, 1, 0})), {20 * side, 35, 50}, 1.f};
            for (Q turn : {Q{}, unit(Q{1, 0, 1, 0}), Q{0, 1, 0, 0}, unit(Q{2, -1, 2, 3})}) {
                T output;
                assert(handFrame::Plan(parent, local, hmd, eye, turn, output));
                const auto expected = hmd + eye + matrix(turn) * (point(parent, local.pos) - hmd);
                assert(approxEqual(point(parent, output.pos), expected));
                assert(approxEqual(parent.rot * output.rot, matrix(turn) * parent.rot * local.rot));
                T adjusted;
                const auto delta = deltaFor(turn, 18);
                assert(handFrame::Plan(parent, local, hmd, eye, turn, adjusted, delta));
                assert(approxEqual(point(parent, adjusted.pos), expected + delta));
                T actual = output;
                assert(handFrame::Restore(actual, local, output));
                assert(approxEqual(actual.pos, local.pos) && approxEqual(actual.rot, local.rot));
                actual = output;
                actual.pos.x += 10;
                assert(handFrame::Restore(actual, local, output));
                assert(actual.pos.x == output.pos.x + 10 && approxEqual(actual.rot, local.rot));
            }
        }
    }
    T result;
    assert(!handFrame::Plan({}, {}, hmd, {33,0,0}, {}, result));
    assert(!handFrame::Plan({}, {}, hmd, {}, {0,0,0,0}, result));
    assert(!handFrame::Plan({}, {}, {std::numeric_limits<float>::infinity(),0,0}, {}, {}, result));
}

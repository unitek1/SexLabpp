#include "../src/Thread/VRHands/FrameSetting.h"
#include <cassert>
#include <iostream>
#include <limits>
struct API {
    double value{};
    unsigned writes{};
    double getSettingDouble(const char*) { return value; }
    void setSettingDouble(const char*, double v) { value = v; ++writes; }
};
int main() {
    using Thread::VRHands::FrameSetting;
    API right, left;
    FrameSetting r{"right"}, l{"left"};
    for (int i=0;i<10000;++i) {
        r.Apply(right); assert(right.value==1 && left.value==0);
        r.Restore(right); assert(right.value==0 && left.value==0);
    }
    right.value=1;right.writes=0;
    r.Apply(right);r.Restore(right);assert(right.value==1 && right.writes==0);
    right.value=0;r.Apply(right);right.value=2;r.Restore(right);assert(right.value==2);
    right.value=0;r.Apply(right);r.Restore(right);
    right.value=1;r.Apply(right);r.Restore(right);assert(right.value==1); // POV change between frames
    left.value=0;l.Apply(left);r.Restore(right);assert(left.value==1);
    l.Restore(left);assert(left.value==0);
    right.value=0;r.Apply(right);r.Restore(right); // begin P+ configuration update
    right.value=1;r.Restore(right);assert(right.value==1); // newer same-value write survives
    FrameSetting interactive{"interactive", 0};
    API mode;mode.value=2;interactive.Apply(mode);assert(mode.value==0);
    interactive.Restore(mode);assert(mode.value==2);
    right.value=std::numeric_limits<double>::quiet_NaN();right.writes=0;
    r.Apply(right);r.Restore(right);assert(right.writes==0);
    std::cout<<"PASS: 10000 frame restores; independent arms, existing tracking, foreign changes, POV changes, invalid settings\n";
}

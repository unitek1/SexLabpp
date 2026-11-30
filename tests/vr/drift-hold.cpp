#include "../../src/PoseTilt/DriftHold.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){driftHold::State s;assert(s.Observe(12,.01f,64));assert(!s.Observe(100,0,64));
for(int i=0;i<10000;++i)assert(!s.Observe(10,.1f,64));
assert(s.Holding());s.Reset();assert(s.Observe(12,0,64));
assert(!s.Observe(std::numeric_limits<float>::quiet_NaN(),0,64));
s.Reset();assert(!s.Observe(std::numeric_limits<float>::infinity(),0,64));
s.Reset();assert(s.Observe(64,0,64));assert(!s.Observe(64.01f,0,64));
std::cout<<"PASS post-VRIK distance latch: no automatic release in 10000 safe samples; explicit reset and nonfinite faults\n";}

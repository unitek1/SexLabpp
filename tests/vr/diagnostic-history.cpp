#include "../../src/PoseTilt/DiagnosticHistory.h"
#include <cassert>
#include <iostream>
#include <limits>
using namespace tilt;
int main(){
 frameDiagnostic::History<4> history;
 assert(!history.AtOrBefore(100));
 for(int i=0;i<6;++i){frameDiagnostic::Sample s;s.time=i*.1;s.frame=i;history.Push(s);}
 assert(!history.AtOrBefore(.15)); // Evicted, never substitute a future sample.
 assert(history.AtOrBefore(.35)->frame==3);
 assert(history.AtOrBefore(100)->frame==5);
 frameDiagnostic::Sample invalid;invalid.time=std::numeric_limits<double>::quiet_NaN();history.Push(invalid);
 assert(history.AtOrBefore(100)->frame==5);
 frameDiagnostic::Sample reset;reset.time=.01;reset.frame=20;history.Push(reset);
 assert(!history.AtOrBefore(0));assert(history.AtOrBefore(100)->frame==20);
 history.Clear();assert(!history.AtOrBefore(100));
 const auto upsideDown=axisAngle({1,0,0},3.14159265359f);
 auto projected=frameDiagnostic::ViewDisplacement({0,1,0},M{},upsideDown);
 assert(std::abs(projected.y+1)<.0001f);
 assert(std::string_view(frameDiagnostic::Axis(projected))=="-Y");
 projected=frameDiagnostic::ViewDisplacement({0,0,1},M{},upsideDown);
 assert(std::string_view(frameDiagnostic::Axis(projected))=="-Z");
 const auto yaw=axisAngle({0,0,1},1.23f);
 projected=frameDiagnostic::ViewDisplacement({0,1,0},yaw,yaw);
 assert(approxEqual(projected,V{0,1,0}));
 assert(std::string_view(frameDiagnostic::Axis({.1f,.2f,.3f}))=="small");
 std::cout<<"Diagnostic history: bounded eviction, timestamp reset, invalid times, receipt-relative selection, 180-degree and shared-yaw projections PASS\n";
}

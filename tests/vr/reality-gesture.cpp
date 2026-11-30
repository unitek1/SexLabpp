#include "../../src/PoseTilt/RealityGesture.h"
#include <cassert>
#include <iostream>
#include <string>
using namespace tilt;
int main(){
 assert(realityGesture::DirectionEvent("SLVR_L_Back"));assert(realityGesture::DirectionEvent("SLVR_R_Down"));
 assert(!realityGesture::DirectionEvent("SLVR_L_Tap"));assert(!realityGesture::DirectionEvent("SLVR_CameraAlign"));
 assert(!realityGesture::Classify({4,4,0}).valid);assert(!realityGesture::Classify({1,0,0}).valid);
 const V axes[]={{10,0,0},{-10,0,0},{0,10,0},{0,-10,0},{0,0,10},{0,0,-10}};
 const char* names[]={"Right","Left","Forward","Back","Up","Down"};
 for(int yaw=0;yaw<36;++yaw){
  frameDiagnostic::History<> h;const auto roomYaw=axisAngle({0,0,1},yaw*.174533f);
  for(int axis=0;axis<6;++axis){
   h.Clear();frameDiagnostic::Sample a;a.time=1;a.frame=1;a.room.rot=roomYaw;a.hmd.rot=roomYaw;
   a.headset={0,0,120};a.left={10,20,100};a.right={-10,20,100};h.Push(a);
   auto b=a;b.time=1.3;b.frame=2;b.left=b.left+axes[axis];b.right=b.right+axes[axis];h.Push(b);
   const auto d=realityGesture::Resolve(h,1.301,false);assert(d.valid&&std::string(d.direction)==names[axis]);
   const auto right=realityGesture::Resolve(h,1.301,true);assert(right.valid&&std::string(right.direction)==names[axis]);
   assert(!realityGesture::Resolve(h,2,true).valid);
  }
 }
 // Real-world facing is captured at window start, not changed by later head turn.
 frameDiagnostic::History<> h;frameDiagnostic::Sample a;a.time=1;a.hmd.rot=axisAngle({0,0,1},1.57079633f);a.left={0,0,100};h.Push(a);
 auto b=a;b.time=1.3;b.hmd.rot=M{};b.left={10,0,100};h.Push(b);
 assert(std::string(realityGesture::Resolve(h,1.301,false).direction)=="Back");
 // Remove common physical HMD/wand translation from the gesture delta.
 h.Clear();a={};a.time=1;h.Push(a);b=a;b.time=1.3;b.headset={20,30,0};b.left=b.headset;h.Push(b);
 assert(!realityGesture::Resolve(h,1.301,false).valid);
 std::cout<<"Reality gestures: six axes, both hands, 36 world yaw angles, frozen physical heading, stale/ambiguous/tap exclusion, common-motion cancellation PASS\n";
}

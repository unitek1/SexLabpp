#include "../../src/PoseTilt/OwnedRotation.h"
#include <cassert>
#include <iostream>
using namespace tilt;
int main(){ownedRotation::Write w;using ownedRotation::Result;
 for(int i=0;i<10000;++i){
  const V p{4,20,125};const T raw{axisAngle({0,0,1},i*.001f),{-4,-20,0},.81f};
  const T applied=rotationSafety::stableAround(raw,p,axisAngle({1,0,0},3.14159265f));
  assert(w.Arm(raw,applied,p));T candidate;ownedRotation::Removal mode;
  T ambiguous=applied;ambiguous.pos=ambiguous.pos+V{0,0,300};
  assert(w.PlanPaired(ambiguous,p,candidate,&mode)==Result::ForeignTranslation&&w.Pending());
  T reset=applied;reset.pos=raw.pos;
  assert(w.PlanPaired(reset,p,candidate,&mode)==Result::Ready);
  assert(approxEqual(candidate.pos,raw.pos)&&approxEqual(candidate.rot,raw.rot));w.Commit();
  assert(w.Arm(raw,applied,p));
  assert(w.PlanPaired(applied,p+V{.1f,0,0},candidate,&mode)==Result::Ready);
  const auto d=point(applied,p+V{.1f,0,0})-point(candidate,p+V{.1f,0,0});assert(dot(d,d)<.0001f);w.Commit();
 }
 std::cout<<"PASS 10000 ambiguous translations defer without losing ownership, known position resets avoid double subtraction, intact writes preserve live pivot\n";
}

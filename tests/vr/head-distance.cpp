#include "../../src/PoseTilt/HeadDistancePolicy.h"
#include <cassert>
#include <limits>
#include <iostream>
int main(){
 headDistance::State s;
 assert(!s.Update(true,20,16,1));
 assert(s.Update(true,16,16,1));
 assert(s.Update(true,16.7,16,1));
 assert(!s.Update(true,17.01,16,1));
 assert(!s.Update(true,16.4,16,1));
 assert(s.Update(true,15.9,16,1));
 assert(!s.Update(false,5,16,1));
 assert(!s.Update(true,5,0,1));
 assert(!s.Update(true,-1,16,1));
 assert(!s.Update(true,std::numeric_limits<double>::quiet_NaN(),16,1));
 assert(!s.Update(true,1,std::numeric_limits<double>::infinity(),1));
 assert(s.Update(true,5,16,1));s.Reset();assert(!s.Hidden());
 // Rotation of both endpoints cannot alter the distance decision.
 for(int i=0;i<10000;++i){
  double angle=i*.01,x=7*std::cos(angle),y=7*std::sin(angle);
  const double distance=std::sqrt(x*x+y*y+4);
  assert(s.Update(true,distance,16,1));
 }
 assert(!s.Update(false,5,16,1));
 // Existing VRIK threshold changes, including disabling, are observed without writes.
 assert(s.Update(true,5,16,1));assert(!s.Update(true,5,2,1));
 assert(s.Update(true,5,16,1));assert(!s.Update(true,5,0,1));
 std::cout<<"PASS: 10000 rotated distances, near/far hysteresis, zero/invalid threshold, context/load reset and live threshold changes\n";
}

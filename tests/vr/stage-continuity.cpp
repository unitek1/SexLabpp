#include "../../src/PoseTilt/StageContinuity.h"
#include "../../src/PoseTilt/LatePosePlan.h"
#include <cassert>
#include <iostream>
using namespace tilt;
using stageContinuity::Action;
using positionStability::Phase;
int main(){
 const auto decide=[](bool hard,bool stage,bool active=true,int mode=0,bool suppressed=false,bool conflict=false,bool same=true,bool tracking=true,Phase phase=Phase::Running){return stageContinuity::Decide(hard,stage,active,mode,suppressed,conflict,same,tracking,phase);};
 assert(decide(false,false)==Action::None);
 assert(decide(true,true)==Action::HardAlignment);assert(decide(true,false,false,2,true,true,false,false,Phase::Fault)==Action::HardAlignment);
 assert(decide(false,true)==Action::Continue);assert(decide(false,true,true,0,false,false,true,true,Phase::Observing)==Action::Continue);
 assert(decide(false,true,false)==Action::Defer);assert(decide(false,true,true,2)==Action::Defer);
 assert(decide(false,true,true,0,true)==Action::Defer);assert(decide(false,true,true,0,false,true)==Action::Defer);
 assert(decide(false,true,true,0,false,false,false)==Action::Defer);assert(decide(false,true,true,0,false,false,true,false)==Action::Defer);
 for(auto phase:{Phase::Settling,Phase::Recovering,Phase::Held,Phase::Fault})assert(decide(false,true,true,0,false,false,true,true,phase)==Action::Defer);
 positionStability::State state;positionStability::Config config;
 for(int i=0;i<100;++i){state.Observe(V{0,0,100},V{0,0,100},.01f,config);}
 assert(state.Current()==Phase::Running);
 Q filtered=quaternion(axisAngle({1,0,0},2.7f));const M turn=axisAngle({0,0,1},.4f);
 for(int stage=0;stage<100;++stage){
  assert(decide(false,true,true,0,false,false,true,true,state.Current())==Action::Continue);
  const auto before=filtered;latePose::Rotation plan;
  const auto target=axisAngle({1,0,0},stage%2?2.8f:2.4f);
  assert(latePose::Plan(target,M{},turn,M{},filtered,false,.011f,.25f,8,180,plan));filtered=plan.filtered;
  assert(angle(filtered)>2.f); // no identity reset during stage notice
  assert(std::abs(dot(before,filtered))>.99f); // preserve interpolation, not initial snap
  assert(state.Observe(V{0,0,100},V{0,0,100},.011f,config)==positionStability::Action::Apply);
 }
 // A genuine fault still requests recovery; a soft stage cannot acknowledge/release it.
 for(int i=0;i<50;++i){state.Observe(V{90,0,100},V{0,0,100},.01f,config);}
 assert(state.Current()==Phase::Recovering&&state.RecoveryUsed());
 assert(decide(false,true,true,0,false,false,true,true,state.Current())==Action::Defer);
 assert(state.Current()==Phase::Recovering&&state.RecoveryUsed());
 assert(decide(true,true,true,0,false,false,true,true,state.Current())==Action::HardAlignment);
 std::cout<<"Stage continuity:100-stage filter/stability preservation, hard/soft priority, inactive/POV/manual/conflict/bone/tracking gates, real fault recovery unchanged PASS\n";
}

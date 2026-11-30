from pathlib import Path
import subprocess
r=Path(__file__).resolve().parents[2];s=(r/'src/Thread/Collision/CollisionHandler.cpp').read_text()
def function(signature):
 a=s.index(signature);b=s.index('{',a);depth=1;i=b+1
 while depth:
  depth+=(s[i]=='{')-(s[i]=='}');i+=1
 return s[a:i]
body='\n'.join(function(sig) for sig in ['bool CollisionHandler::ShouldFreezeController','void CollisionHandler::ApplyActorLock','void CollisionHandler::Hook_ApplyMovementDelta'])
thunk=function('static void Thunk(T* a_actor, bool a_forceRec)').replace('static void Thunk(T* a_actor, bool a_forceRec)','void CollisionHandler::TestMoveHavok(RE::Actor* a_actor, bool a_forceRec)')
pre=r'''#include <cassert>
#include <set>
#include <iostream>
#include "../../src/Util/VRMovementPolicy.h"
namespace REL {struct Module {inline static bool vr=false;static bool IsVR(){return vr;}};}
namespace RE {
using FormID=unsigned;
struct hkVector4 {int value=0;};
struct Controller {hkVector4 outVelocity{7},initialVelocity{7},velocityMod{7},pushDelta{7};struct {hkVector4 surfaceVelocity{7};}surfaceInfo;float pitchAngle=3,rollAngle=4;int zeroCalls=0;void SetLinearVelocityImpl(hkVector4){++zeroCalls;}};
struct Actor {bool player=false,attached=true,footIK=true;FormID id=1;Controller controller;int detachCalls=0,moveCalls=0;bool IsPlayerRef(){return player;}FormID GetFormID(){return id;}Controller* GetCharController(){return &controller;}void DetachCharController(){attached=false;++detachCalls;}void MoveHavok(bool){attached=true;++moveCalls;}};
}
namespace Thread::Collision {
struct CollisionHandler {
inline static std::set<unsigned> cache;
inline static int movementCalls=0;
static bool HasActor(unsigned id){return cache.contains(id);}
static bool ShouldFreezeController(RE::Actor*);
static void ApplyActorLock(RE::Actor*,bool);
static void Hook_ApplyMovementDelta(RE::Actor*,float);
static void TestMoveHavok(RE::Actor*,bool);
static void SetFootIKEnabled(RE::Actor* a,bool enabled){a->footIK=enabled;}
inline static void(*_originalApplyMovementDelta)(RE::Actor*,float)=+[](RE::Actor*,float){++movementCalls;};
inline static void(*original)(RE::Actor*,bool)=+[](RE::Actor* a,bool force){a->MoveHavok(force);};
};
'''
main=r'''}
int main(){using Thread::Collision::CollisionHandler;
for(bool vr:{false,true})for(bool player:{false,true}){
 REL::Module::vr=vr;RE::Actor actor;actor.player=player;
 CollisionHandler::cache={actor.id};CollisionHandler::movementCalls=0;
 const bool freeze=!(vr&&player);
 CollisionHandler::ApplyActorLock(&actor,true);
 assert(!actor.footIK);assert(actor.attached==!freeze);
 assert(actor.detachCalls==(freeze?1:0));assert(actor.controller.zeroCalls==(freeze?1:0));
 if(!freeze){assert(actor.controller.outVelocity.value==7);assert(actor.controller.pitchAngle==3);}
 CollisionHandler::Hook_ApplyMovementDelta(&actor,.01f);
 assert(CollisionHandler::movementCalls==(freeze?0:1));
 // Engine reattachment must not re-lock the VR player, but must re-lock NPC/desktop actors.
 CollisionHandler::TestMoveHavok(&actor,false);assert(actor.attached==!freeze);
 CollisionHandler::cache.clear();
 CollisionHandler::ApplyActorLock(&actor,false);assert(actor.attached&&actor.footIK);
 CollisionHandler::Hook_ApplyMovementDelta(&actor,.01f);
 assert(CollisionHandler::movementCalls==(freeze?1:2));
}
CollisionHandler::ApplyActorLock(nullptr,true);
std::cout<<"PASS: actual collision lock functions; SE/AE/VR player/NPC, velocity preservation, movement delta, MoveHavok reattachment and release\n";
}
'''
p=r/'tests/vr/collision-lock.cpp';p.write_text(pre+body+'\n'+thunk+main)
out=r/'tests/vr/logs';out.mkdir(exist_ok=True)
subprocess.run(['g++','-std=c++20','-Wall','-Wextra','-Werror',str(p),'-o',str(out/'collision-lock')],check=True)
result=subprocess.check_output([str(out/'collision-lock')],text=True);(out/'collision-lock-test.log').write_text(result);print(result,end='')

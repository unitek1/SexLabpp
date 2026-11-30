#include <cassert>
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
bool CollisionHandler::ShouldFreezeController(RE::Actor* a_actor)
    {
        // Desktop actors and VR NPCs use upstream's controller-detachment lock.
        // The VR player's physical controller must remain usable for free-camera
        // movement; VRIK independently keeps the visible scene body at its slot.
        return a_actor && VRMovementPolicy::FreezeActorController(REL::Module::IsVR(), a_actor->IsPlayerRef());
    }
void CollisionHandler::ApplyActorLock(RE::Actor* a_actor, bool a_locked)
    {
        if (!a_actor)
            return;
        if (!ShouldFreezeController(a_actor)) {
            // Do not zero velocity or detach/reconnect the VR player controller.
            // Scene foot-IK policy still applies, and is restored on release.
            SetFootIKEnabled(a_actor, !a_locked);
            return;
        }

        if (auto* controller = a_actor->GetCharController()) {
            const RE::hkVector4 zeroVec{};
            controller->SetLinearVelocityImpl(zeroVec);
            controller->outVelocity = zeroVec;
            controller->initialVelocity = zeroVec;
            controller->velocityMod = zeroVec;
            controller->pushDelta = zeroVec;
            controller->surfaceInfo.surfaceVelocity = zeroVec;
            if (a_locked) {
                controller->pitchAngle = 0.0f;
                controller->rollAngle = 0.0f;
            }
        }

        if (a_locked) {
            // Retains the controller and invalidates its foot-IK raycast cache.
            // RagdollStartHandler uses the same underlying controller/world disconnection.
            a_actor->DetachCharController();
        } else {
            // Align and reconnect the controller, as on get-up/resurrection.
            a_actor->MoveHavok(false);
        }
        SetFootIKEnabled(a_actor, !a_locked);
    }
void CollisionHandler::Hook_ApplyMovementDelta(RE::Actor* a_actor, float a_delta)
    {
        // Movement application (at 1405D87F0) consumes movementcontroller output and
        // cached animation deltas, including rotation. Detachment skips ordinary controller
        // simulation when its world is null, but explicit position/rotation paths remain...
        // So this hook preserves a strict movement lock while skeletal animation continues.
        if (a_actor && HasActor(a_actor->GetFormID()) && ShouldFreezeController(a_actor)) {
            return;
        }
        _originalApplyMovementDelta(a_actor, a_delta);
    }
void CollisionHandler::TestMoveHavok(RE::Actor* a_actor, bool a_forceRec)
        {
            // MoveHavok also aligns the controller and binds it to the current skeleton. We need to preserve that synchronization
            original(a_actor, a_forceRec);
            if (HasActor(a_actor->GetFormID()) && ShouldFreezeController(a_actor)) {
                // The original has just changed Havok state in this context, so detach
                // here too instead of leaving the controller attached until a queued task.
                ApplyActorLock(a_actor, true);
            }
        }}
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

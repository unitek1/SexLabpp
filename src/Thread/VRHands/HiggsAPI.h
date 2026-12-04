#pragma once
#include <RE/Skyrim.h>
#include <SKSE/SKSE.h>

// HIGGS interface 001 ABI prefix; no virtual destructor (slot order is fixed).
namespace Thread::VRHands {
class HiggsApi {
public:
    using RefCallback=void(*)(bool,RE::TESObjectREFR*);
    using FormCallback=void(*)(bool,RE::TESForm*);
    using CollisionCallback=void(*)(bool,float,float);
    using NoArgCallback=void(*)();
    enum class FilterResult:std::uint8_t {Continue,Collide,Ignore};
    using FilterCallback=FilterResult(*)(void*,std::uint32_t,std::uint32_t);
    virtual unsigned int GetBuildNumber()=0;
    virtual void AddPulledCallback(RefCallback)=0;
    virtual void AddGrabbedCallback(RefCallback)=0;
    virtual void AddDroppedCallback(RefCallback)=0;
    virtual void AddStashedCallback(FormCallback)=0;
    virtual void AddConsumedCallback(FormCallback)=0;
    virtual void AddCollisionCallback(CollisionCallback)=0;
    virtual void GrabObject(RE::TESObjectREFR*,bool)=0;
    virtual RE::TESObjectREFR* GetGrabbedObject(bool)=0;
    virtual bool IsHandInGrabbableState(bool)=0;
    virtual void DisableHand(bool)=0;
    virtual void EnableHand(bool)=0;
    virtual bool IsDisabled(bool)=0;
    virtual void DisableWeaponCollision(bool)=0;
    virtual void EnableWeaponCollision(bool)=0;
    virtual bool IsWeaponCollisionDisabled(bool)=0;
    virtual bool IsTwoHanding()=0;
    virtual void AddStartTwoHandingCallback(NoArgCallback)=0;
    virtual void AddStopTwoHandingCallback(NoArgCallback)=0;
    virtual bool CanGrabObject(bool)=0;
    virtual void AddCollisionFilterComparisonCallback(FilterCallback)=0;
    virtual void AddPrePhysicsStepCallback(void(*)(void*))=0;
    virtual std::uint64_t GetHiggsLayerBitfield()=0;
    virtual void SetHiggsLayerBitfield(std::uint64_t)=0;
    virtual RE::NiObject* GetHandRigidBody(bool)=0;
    virtual RE::NiObject* GetWeaponRigidBody(bool)=0;
    virtual RE::NiObject* GetGrabbedRigidBody(bool)=0;
    virtual void ForceWeaponCollisionEnabled(bool)=0;
    virtual bool IsHoldingObject(bool)=0;
    virtual void GetFingerValues(bool,float[5])=0;
    virtual void AddPreVrikPreHiggsCallback(NoArgCallback)=0;
    virtual void AddPreVrikPostHiggsCallback(NoArgCallback)=0;
    virtual void AddPostVrikPreHiggsCallback(NoArgCallback)=0;
    virtual void AddPostVrikPostHiggsCallback(NoArgCallback)=0;
    virtual bool Deprecated1(const std::string_view&,double&)=0;
    virtual bool Deprecated2(const std::string&,double)=0;
    virtual RE::NiTransform GetGrabTransform(bool)=0;
    virtual void SetGrabTransform(bool,const RE::NiTransform&)=0;
    virtual bool GetSettingDouble(const char*,double&)=0;
    virtual bool SetSettingDouble(const char*,double)=0;
};
}

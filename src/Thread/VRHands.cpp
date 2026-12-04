#include "VRHands.h"
#include "VRHands/HiggsAPI.h"
#include "VRHands/Policy.h"
#include "VRHands/VrikAPI.h"
#include "VRHands/FrameSetting.h"
#include "RE/B/BSOpenVR.h"
#include <Windows.h>
#include <array>
#include <atomic>
#include <mutex>

namespace Thread::VRHands
{
    namespace
    {
        HiggsApi* api{};
        VrikApi* vrik{};
        std::atomic_uint desired{};
        std::array<FrameSetting, 3> tracking{{{"enableRightArm"}, {"enableLeftArm"}, {"enableInteractiveHands", 0}}};
        unsigned tracked{}, configuring{};
        std::mutex trackingMutex;
        void RestoreSettings()
        {
            if (vrik) for (auto& setting : tracking) setting.Restore(*vrik);
        }
        void RestoreTracking()
        {
            std::scoped_lock lock(trackingMutex);
            RestoreSettings();
        }
        void Publish(unsigned suppress, unsigned follow)
        {
            const auto previous = desired.exchange(suppress);
            if (previous != suppress || tracked != follow)
                logger::info("[SLP_VR_HANDS] suppressed_mask={} tracked_mask={} (right=1 left=2)", suppress, follow);
            tracked = follow;
        }
        std::atomic_bool loaded{};
        using Refresh = void (*)(RE::bhkWorldObject*);
        Refresh refresh{};
        struct Hand
        {
            RE::NiPointer<RE::bhkRigidBody> body;
            std::uint32_t before{};
        };
        std::array<Hand, 2> hands;

        void Write(Hand& hand, bool suppress)
        {
            auto* rigid = hand.body ? static_cast<RE::hkpRigidBody*>(hand.body->referencedObject.get()) : nullptr;
            if (!rigid) return;
            auto& filter = rigid->collidable.broadPhaseHandle.collisionFilterInfo.filter;
            const auto next = suppress ? Policy::Disable(filter) : Policy::Restore(filter, hand.before);
            if (next != filter) {
                filter = next;
                if (rigid->world) refresh(hand.body.get());
            }
        }
        void Release(Hand& hand)
        {
            Write(hand, false);
            hand = {};
        }
        // HIGGS invokes this under its physics-step boundary; the VM never writes bodies.
        void Physics(void*)
        {
            const unsigned mask = loaded.load() ? desired.load() : 0;
            for (unsigned i = 0; i < hands.size(); ++i) {
                auto& hand = hands[i];
                if (!(mask & (1u << i))) { Release(hand); continue; }
                auto* current = api->GetHandRigidBody(i != 0);
                if (current != hand.body.get()) Release(hand);
                if (!current) continue;
                auto* body = static_cast<RE::bhkRigidBody*>(current);
                auto* rigid = static_cast<RE::hkpRigidBody*>(body->referencedObject.get());
                if (!rigid) continue;
                const auto filter = rigid->collidable.broadPhaseHandle.collisionFilterInfo.filter;
                if (!hand.body || (filter & Policy::Mask) != Policy::Ghost) {
                    if ((filter & Policy::Mask) != 56) { Release(hand); continue; }
                    hand.body.reset(body);
                    hand.before = filter;
                }
                Write(hand, true);
            }
        }
        void Sample()
        {
            std::scoped_lock frame(trackingMutex);
            RestoreSettings();
            int button = -1;
            if (loaded.load()) {
                std::scoped_lock lock(Settings::vrHandsMutex);
                if (Settings::bVRHandsGrabCollision) button = Settings::iVRHandsCollisionButton;
            }
            if (button < 0 || button > 2) { Publish(0, 0); return; }
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            const auto rank = player && GameForms::AnimatingFaction ?
                player->GetFactionRank(const_cast<RE::TESFaction*>(GameForms::AnimatingFaction), true) : -1;
            const bool scene = player && !player->IsDead() && ui &&
                !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) && (rank == 1 || rank == 2);
            if (!scene) { Publish(0, 0); return; }
            auto* system = RE::BSOpenVR::GetIVRSystem();
            unsigned mask = 0, follow = 0;
            for (unsigned i = 0; i < hands.size(); ++i) {
                const auto role = i ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand;
                const auto device = system ? system->GetTrackedDeviceIndexForControllerRole(role) : vr::k_unTrackedDeviceIndexInvalid;
                vr::VRControllerState_t state{};
                const bool valid = system && device != vr::k_unTrackedDeviceIndexInvalid && system->IsTrackedDeviceConnected(device) &&
                    system->GetControllerState(device, &state, sizeof(state));
                const bool grip = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
                const bool trigger = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0;
                if (!valid) continue;
                if (Policy::Button(button, grip, trigger) || api->IsHoldingObject(i != 0)) {
                    if (vrik && !configuring) { tracking[i].Apply(*vrik); follow |= 1u << i; }
                } else mask |= 1u << i;
            }
            if (follow) tracking[2].Apply(*vrik);
            Publish(mask, follow);
        }
    }
    void Initialize()
    {
        if (!REL::Module::IsVR() || api) return;
        struct Message { void* (*get)(unsigned int){}; } message;
        auto* messaging = SKSE::GetMessagingInterface();
        if (!messaging || !messaging->Dispatch(0xF9279A57, &message, sizeof(message), "HIGGS") || !message.get) return;
        auto* candidate = static_cast<HiggsApi*>(message.get(1));
        if (!candidate || candidate->GetBuildNumber() < 1101000) {
            logger::warn("[SLP_VR_HANDS] Grab collision requires HIGGS 1.10.10 or newer; feature inactive");
            return;
        }
        const auto address = REL::Module::get().base() + 0xDF88D0;
        MEMORY_BASIC_INFORMATION info{};
        if (!VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) || info.State != MEM_COMMIT ||
            (info.Protect & PAGE_GUARD) || !(info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY))) return;
        refresh = reinterpret_cast<Refresh>(address);
        api = candidate;
        message = {};
        if (messaging->Dispatch(0xF2AFAEE6, &message, sizeof(message), "VRIK") && message.get)
            vrik = static_cast<VrikApi*>(message.get(1));
        if (vrik && vrik->getBuildNumber() < 80123) vrik = nullptr;
        if (!vrik) logger::warn("[SLP_VR_HANDS] VRIK interface unavailable; collision control only");
        api->AddPreVrikPreHiggsCallback(Sample);
        api->AddPostVrikPostHiggsCallback(RestoreTracking);
        api->AddPrePhysicsStepCallback(Physics);
        logger::info("[SLP_VR_HANDS] Per-hand grab collision available; HIGGS build={}", api->GetBuildNumber());
    }
    void ConfigUpdate(bool begin)
    {
        if (!REL::Module::IsVR()) return;
        std::scoped_lock lock(trackingMutex);
        if (begin) { RestoreSettings(); ++configuring; }
        else if (configuring) --configuring;
    }
    void SetLoaded(bool ready)
    {
        std::scoped_lock lock(trackingMutex);
        RestoreSettings();
        configuring = 0;
        Publish(0, 0);
        loaded = ready;
    }
}

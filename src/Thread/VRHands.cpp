#include "VRHands.h"
#include "VRHands/HiggsAPI.h"
#include "VRHands/Policy.h"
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
        std::atomic_bool loaded{};
        std::atomic_uint desired{};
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
                auto* current = api->GetHandRigidBody(i != 0);
                if (!(mask & (1u << i)) || current != hand.body.get()) Release(hand);
                if (!(mask & (1u << i)) || !current) continue;
                auto* body = static_cast<RE::bhkRigidBody*>(current);
                auto* rigid = static_cast<RE::hkpRigidBody*>(body->referencedObject.get());
                if (!rigid) continue;
                const auto filter = rigid->collidable.broadPhaseHandle.collisionFilterInfo.filter;
                if (!hand.body) {
                    if ((filter & 0x7f) != 56 || (filter & 0x4000)) continue;
                    hand.body.reset(body);
                    hand.before = filter;
                } else if ((filter & Policy::Mask) != Policy::Ghost) {
                    // HIGGS can rewrite its hand filter; do not suppress a foreign layer.
                    if ((filter & 0x7f) != 56 || (filter & 0x4000)) { hand = {}; continue; }
                    hand.before = filter;
                }
                Write(hand, true);
            }
        }
        void Sample()
        {
            auto* player = RE::PlayerCharacter::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            const auto rank = player && GameForms::AnimatingFaction ?
                player->GetFactionRank(const_cast<RE::TESFaction*>(GameForms::AnimatingFaction), true) : -1;
            const bool scene = loaded.load() && player && !player->IsDead() && ui &&
                !ui->IsMenuOpen(RE::MainMenu::MENU_NAME) && (rank == 1 || rank == 2);
            bool enabled;
            int button;
            {
                std::scoped_lock lock(Settings::vrHandsMutex);
                enabled = Settings::bVRHandsGrabCollision;
                button = Settings::iVRHandsCollisionButton;
            }
            if (!scene || !enabled || button < 0 || button > 2) { desired = 0; return; }
            auto* system = RE::BSOpenVR::GetIVRSystem();
            unsigned mask = 0;
            for (unsigned i = 0; i < hands.size(); ++i) {
                const auto role = i ? vr::TrackedControllerRole_LeftHand : vr::TrackedControllerRole_RightHand;
                const auto device = system ? system->GetTrackedDeviceIndexForControllerRole(role) : vr::k_unTrackedDeviceIndexInvalid;
                vr::VRControllerState_t state{};
                const bool valid = system && device != vr::k_unTrackedDeviceIndexInvalid && system->IsTrackedDeviceConnected(device) &&
                    system->GetControllerState(device, &state, sizeof(state));
                const bool grip = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_Grip)) != 0;
                const bool trigger = (state.ulButtonPressed & vr::ButtonMaskFromId(vr::k_EButton_SteamVR_Trigger)) != 0;
                if (Policy::Suppress(scene, enabled, valid, Policy::Button(button, grip, trigger), api->IsHoldingObject(i != 0)))
                    mask |= 1u << i;
            }
            desired = mask;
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
        api->AddPreVrikPreHiggsCallback(Sample);
        api->AddPrePhysicsStepCallback(Physics);
        logger::info("[SLP_VR_HANDS] Per-hand grab collision available; HIGGS build={}", api->GetBuildNumber());
    }
    void SetLoaded(bool ready)
    {
        desired = 0;
        loaded = ready;
    }
}

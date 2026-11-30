#pragma once
#include "Thread/Interface/SceneHUD.h"
#include "Util/VRCamera.h"
#include <chrono>
#include <cmath>
#include <map>
#include <mutex>

// Observation only: never consume, rewrite, or synthesize input events.
namespace VRInputTrace
{
    struct Sample
    {
        unsigned count{};
        float x{}, y{};
    };
    inline std::mutex mutex;
    inline std::map<std::string, Sample> samples;
    inline unsigned queueCalls{}, dispatchCalls{};
    inline float preMove{}, preLook{}, postMove{}, postLook{};
    inline auto nextReport = std::chrono::steady_clock::now();

    inline void Observe(RE::InputEvent* const* events, bool dispatched)
    {
        std::lock_guard lock(mutex);
        ++(dispatched ? dispatchCalls : queueCalls);
        if (!events)
            return;
        unsigned budget = 512;
        for (auto* e = *events; e && budget--; e = e->next) {
            const auto type = static_cast<unsigned>(e->GetEventType());
            const auto* id = e->AsIDEvent();
            // Retain VR event types 6/7 as opaque events: their payload is not ThumbstickEvent.
            const auto key = std::format("stage={} device={} type={} id={} event={}",
                dispatched ? "dispatch" : "queue", static_cast<unsigned>(e->GetDevice()), type,
                id ? id->GetIDCode() : 0, e->QUserEvent().c_str());
            // Bound diagnostic storage even if another plugin emits unusual event names.
            if (samples.size() >= 128 && !samples.contains(key))
                continue;
            auto& s = samples[key];
            ++s.count;
            if (const auto* stick = e->AsThumbstickEvent()) {
                if (std::abs(stick->xValue) > std::abs(s.x))
                    s.x = stick->xValue;
                if (std::abs(stick->yValue) > std::abs(s.y))
                    s.y = stick->yValue;
            }
        }
    }

    struct Sink final : RE::BSTEventSink<RE::InputEvent*>
    {
        RE::BSEventNotifyControl ProcessEvent(RE::InputEvent* const* e, RE::BSTEventSource<RE::InputEvent*>*) override
        {
            Observe(e, true);
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    inline Sink sink;

    struct QueueHook
    {
        static void Thunk(RE::BSTEventSource<RE::InputEvent*>* source, RE::InputEvent* const* events)
        {
            Observe(events, false);
            original(source, events);
        }
        static inline REL::Relocation<decltype(Thunk)> original;
    };

    inline void Install()
    {
        if (!REL::Module::IsVR())
            return;
        auto* manager = RE::BSInputDeviceManager::GetSingleton();
        if (!manager) {
            logger::error("[SLP_VR_INPUT] input manager unavailable; trace not installed");
            return;
        }
        manager->PrependEventSink(&sink);
        // Same verified engine dispatch call as SKSE Menu Framework. Install at DataLoaded,
        // after plugin Load hooks, to observe the queue before calling the existing hook chain.
        const auto address = REL::RelocationID(67315, 68617, 67315).address() + 0x81;
        QueueHook::original = SKSE::GetTrampoline().write_call<5>(address, QueueHook::Thunk);
        logger::info("[SLP_VR_INPUT] trace installed; queue=before existing hook chain; dispatch=event sink; no input mutation; types6/7 opaque");
    }

    inline void Frame(bool after)
    {
        auto* controls = RE::PlayerControls::GetSingleton();
        if (!controls)
            return;
        const auto& d = controls->data;
        const float m = std::max(std::abs(d.moveInputVec.x), std::abs(d.moveInputVec.y));
        const float l = std::max(std::abs(d.lookInputVec.x), std::abs(d.lookInputVec.y));
        std::lock_guard lock(mutex);
        (after ? postMove : preMove) = std::max(after ? postMove : preMove, m);
        (after ? postLook : preLook) = std::max(after ? postLook : preLook, l);
        const auto now = std::chrono::steady_clock::now();
        if (!after || now < nextReport)
            return;
        nextReport = now + std::chrono::seconds(1);
        auto* player = RE::PlayerCharacter::GetSingleton();
        const bool scene = player && Thread::Collision::CollisionHandler::HasActor(player->GetFormID());
        if (scene || !samples.empty()) {
            auto* cm = RE::ControlMap::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            logger::info("[SLP_VR_INPUT] state scene={} mode={} paused={} hud_focus={} movement_enabled={} looking_enabled={} queue_calls={} dispatch_calls={} pre_move={} pre_look={} post_move={} post_look={}",
                scene, Settings::iPOVModeVR, ui && ui->GameIsPaused(), Thread::Interface::SceneHUD::GetSingleton().IsFocused(),
                cm && cm->IsMovementControlsEnabled(), cm && cm->IsLookingControlsEnabled(), queueCalls, dispatchCalls, preMove, preLook, postMove, postLook);
            for (const auto& [key, s] : samples)
                logger::info("[SLP_VR_INPUT] {} count={} thumb_x_peak={} thumb_y_peak={}", key, s.count, s.x, s.y);
            if (scene && VRCamera::api) {
                auto* api = VRCamera::api;
                logger::info("[SLP_VR_HMD] mode={} lockHmdToBody={} min={} max={} speed={} lockPosition={} lockRotation={} heightLock={} heightSpeed={}",
                    Settings::iPOVModeVR, api->getSettingDouble("lockHmdToBody"), api->getSettingDouble("lockHmdMinThreshold"),
                    api->getSettingDouble("lockHmdMaxThreshold"), api->getSettingDouble("lockHmdSpeed"), api->getSettingDouble("lockPosition"),
                    api->getSettingDouble("lockRotation"), api->getSettingDouble("lockHeightToBody"), api->getSettingDouble("heightAdjustSpeed"));
            }
        }
        samples.clear();
        queueCalls = dispatchCalls = 0;
        preMove = preLook = postMove = postLook = 0;
    }
}

#pragma once
#include "HandPhysics.h"
#include "RuntimeSupport.h"
#include "ScenePolicy.h"
#include "Util/SceneOptions.h"
#include <Windows.h>

namespace SceneHands
{
    inline bridge::HandPhysics physics;
    inline bool available = false;
    inline bool active = false;
    inline std::atomic_bool loaded = false;

    inline void SetActive(bool want)
    {
        physics.Request(want);
        if (active != want) {
            active = want;
            logger::info("[SLP_VR_HANDS] suppression_requested={}", want);
        }
    }
    // Physics suppression and camera scene membership are separate policies.
    inline bool InScene()
    {
        if (!REL::Module::IsVR() || !loaded.load())
            return false;
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto rank = player && GameForms::AnimatingFaction ? player->GetFactionRank(const_cast<RE::TESFaction*>(GameForms::AnimatingFaction), true) : -1;
        return handpatch::PlayerSceneActive(loaded.load(), player && !player->IsDead(), rank);
    }
    inline void Step(void*) { physics.Step(); }
    inline void Acquire()
    {
        if (!REL::Module::IsVR() || available || !bridge::supportsRuntime(REL::Module::get().version().pack()))
            return;
        struct Message
        {
            void* (*get)(unsigned int) = nullptr;
        } message;
        SKSE::GetMessagingInterface()->Dispatch(0xF9279A57, &message, sizeof(Message*), "HIGGS");
        auto* api = message.get ? static_cast<bridge::HiggsAPI*>(message.get(1)) : nullptr;
        MEMORY_BASIC_INFORMATION info{};
        const auto address = REL::Module::get().base() + 0xDF88D0;
        const bool executable = VirtualQuery(reinterpret_cast<void*>(address), &info, sizeof(info)) && info.State == MEM_COMMIT &&
                                !(info.Protect & PAGE_GUARD) && (info.Protect & (PAGE_EXECUTE | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY));
        if (api && api->GetBuildNumber() >= 1060000 && executable) {
            physics.Initialize(api);
            api->AddPrePhysicsStepCallback(Step);
            available = true;
            logger::info("[SLP_VR_HANDS] HIGGS available=true build={}", api->GetBuildNumber());
        } else
            logger::warn("[SLP_VR_HANDS] HIGGS unavailable/too old or physics helper unsupported; camera unchanged");
    }
    inline void Tick()
    {
        if (!available)
            return;
        if (!loaded.load() || (RE::UI::GetSingleton() && RE::UI::GetSingleton()->IsMenuOpen(RE::MainMenu::MENU_NAME))) {
            SetActive(false);
            return;
        }
        auto* player = RE::PlayerCharacter::GetSingleton();
        const auto rank = player && GameForms::AnimatingFaction ? player->GetFactionRank(const_cast<RE::TESFaction*>(GameForms::AnimatingFaction), true) : -1;
        SetActive(SceneOptions::Get().suppressHiggs && handpatch::ShouldSuppress(loaded.load(), player && !player->IsDead(), rank));
    }
    inline void OnLoadBoundary(bool ready)
    {
        loaded = ready;
        SetActive(false);
    }
}

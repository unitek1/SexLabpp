#include "ScenePlanck.h"
#include "ParticipantLeases.h"
#include "Util/SceneOptions.h"
#include <mutex>
namespace ScenePlanck
{
    namespace
    {
        // ABI prefix only, matching official IPlanckInterface001 / installed Stability 1.3.4.
        // No virtual destructor. The two deprecated slots must remain in place.
        struct Interface
        {
            virtual unsigned int GetBuildNumber() = 0;
            virtual bool Deprecated1(const std::string_view&, double&) = 0;
            virtual bool Deprecated2(const std::string&, double) = 0;
            virtual void AddIgnoredActor(RE::Actor*) = 0;
            virtual void RemoveIgnoredActor(RE::Actor*) = 0;
        };
        Interface* api{};
        bool attempted = false, ready = false, suppressed = false;
        std::mutex mutex;
        sceneplanck::ParticipantLeases<RE::NiPointer<RE::Actor>> participants;
        void Release(const RE::NiPointer<RE::Actor>& actor)
        {
            if (suppressed)
                api->RemoveIgnoredActor(actor.get());
            logger::info("[SLP_VR_PLANCK] release actor={:X}; P+ owner released; exclusion_was_active={}", actor->GetFormID(), suppressed);
        }
        void SyncEnabled()
        {
            const bool want = SceneOptions::Get().suppressPlanck;
            if (want == suppressed)
                return;
            participants.ForEach([&](const auto& actor) {
                if (want)
                    api->AddIgnoredActor(actor.get());
                else
                    api->RemoveIgnoredActor(actor.get());
            });
            suppressed = want;
            logger::info("[SLP_VR_PLANCK] MCM suppression={} tracked_participants={}", want, participants.Size());
        }
    }
    void Tick()
    {
        if (!api)
            return;
        std::scoped_lock lock(mutex);
        if (ready)
            SyncEnabled();
    }
    void Acquire()
    {
        if (!REL::Module::IsVR() || attempted)
            return;
        attempted = true;
        struct Message
        {
            void* (*get)(unsigned int) = nullptr;
        } message;
        SKSE::GetMessagingInterface()->Dispatch(0x92F38745, &message, sizeof(Message*), "PLANCK");
        api = message.get ? static_cast<Interface*>(message.get(1)) : nullptr;
        logger::info("[SLP_VR_PLANCK] participant exclusion API available={} build={}; no global configuration changes", api != nullptr, api ? api->GetBuildNumber() : 0);
    }
    void Add(RE::Actor* actor, std::uint64_t owner)
    {
        if (!api || !actor || actor->IsPlayerRef())
            return;
        std::scoped_lock lock(mutex);
        if (!ready)
            return;
        SyncEnabled();
        participants.Add(actor->GetFormID(), RE::NiPointer<RE::Actor>{ actor }, owner, [](const auto& ref) {
            if (suppressed)
                api->AddIgnoredActor(ref.get());
            logger::info("[SLP_VR_PLANCK] track actor={:X}; PLANCK exclusion_active={}", ref->GetFormID(), suppressed);
        });
    }
    void RemoveOwner(std::uint64_t owner)
    {
        if (!api)
            return;
        std::scoped_lock lock(mutex);
        participants.RemoveOwner(owner, Release);
    }
    void OnLoadBoundary(bool value)
    {
        if (!api)
            return;
        std::scoped_lock lock(mutex);
        ready = false;
        participants.Clear(Release);
        ready = value;
        logger::info("[SLP_VR_PLANCK] load boundary ready={}", ready);
    }
    void Clear(const char* reason)
    {
        if (!api)
            return;
        std::scoped_lock lock(mutex);
        const auto count = participants.Size();
        participants.Clear(Release);
        if (count)
            logger::info("[SLP_VR_PLANCK] cleared {} participants at {}", count, reason);
    }
}

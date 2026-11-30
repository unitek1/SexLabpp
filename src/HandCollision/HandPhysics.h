#pragma once
#include "HandPhysicsPolicy.h"
#include "HiggsAPI.h"
#include <array>
#include <atomic>
namespace bridge
{
    class HandPhysics
    {
        HiggsAPI* api = nullptr;
        std::atomic_bool requested = false;
        bool applied = false;
        using Refresh = void (*)(RE::bhkWorldObject*);
        Refresh refresh = nullptr;
        std::array<DisableLease, 2> hands{}, weapons{};
        struct Body
        {
            RE::NiPointer<RE::bhkRigidBody> wrapper;
            std::uint32_t before = 0;
        };
        std::array<Body, 6> bodies{};
        std::uint64_t updates = 0;
        std::size_t lastBodyCount = 0;
        void Write(Body& body, bool disable)
        {
            if (!body.wrapper)
                return;
            auto* rigid = static_cast<RE::hkpRigidBody*>(body.wrapper->referencedObject.get());
            if (!rigid)
                return;
            auto& filter = rigid->collidable.broadPhaseHandle.collisionFilterInfo.filter;
            auto next = disable ? suppressHandFilter(filter) : restoreHandFilter(filter, body.before);
            if (next == filter)
                return;
            filter = next;
            // Official HIGGS/PLANCK VR helper. Refresh existing contact agents too.
            if (rigid->world)
                refresh(body.wrapper.get());
            ++updates;
        }
        void RestoreBodies()
        {
            for (auto& body : bodies) {
                Write(body, false);
                body = {};
            }
        }

      public:
        void Initialize(HiggsAPI* value)
        {
            api = value;
            // Skyrim VR 1.4.15 only, guarded by plugin Query/Load. Official HIGGS offsets.cpp.
            refresh = reinterpret_cast<Refresh>(REL::Module::get().base() + 0xDF88D0);
        }
        void Request(bool value) { requested.store(value); }
        // Only called by HIGGS immediately before physics, never by the timer/VM thread.
        void Step()
        {
            if (!api)
                return;
            const bool want = requested.load();
            if (!want) {
                if (!applied)
                    return;
                RestoreBodies();
                for (int i = 0; i < 2; ++i) {
                    hands[i].release([&] { return api->IsDisabled(i != 0); }, [&] { api->EnableHand(i != 0); });
                    weapons[i].release([&] { return api->IsWeaponCollisionDisabled(i != 0); }, [&] { api->EnableWeaponCollision(i != 0); });
                }
                applied = false;
                SKSE::log::info("Hand physics restored; filter updates={}", updates);
                return;
            }
            if (!applied) {
                for (int i = 0; i < 2; ++i) {
                    hands[i].acquire([&] { return api->IsDisabled(i != 0); }, [&] { api->DisableHand(i != 0); });
                    weapons[i].acquire([&] { return api->IsWeaponCollisionDisabled(i != 0); }, [&] { api->DisableWeaponCollision(i != 0); });
                }
                applied = true;
                updates = 0;
                lastBodyCount = 0;
                SKSE::log::info("Hand physics suppressed: both hands, weapons and held bodies");
            }
            for (int i = 0; i < 2; ++i) {
                hands[i].enforce([&] { return api->IsDisabled(i != 0); }, [&] { api->DisableHand(i != 0); });
                weapons[i].enforce([&] { return api->IsWeaponCollisionDisabled(i != 0); }, [&] { api->DisableWeaponCollision(i != 0); });
            }
            std::array<RE::NiObject*, 6> current{ api->GetHandRigidBody(false), api->GetHandRigidBody(true),
                api->GetWeaponRigidBody(false), api->GetWeaponRigidBody(true), api->GetGrabbedRigidBody(false), api->GetGrabbedRigidBody(true) };
            // Restore bodies which were dropped/replaced before suppressing the new set.
            for (auto& body : bodies) {
                if (body.wrapper && std::find(current.begin(), current.end(), body.wrapper.get()) == current.end()) {
                    Write(body, false);
                    body = {};
                }
            }
            for (auto* object : current) {
                if (!object)
                    continue;
                auto* wrapper = static_cast<RE::bhkRigidBody*>(object);  // HIGGS API contract
                auto found = std::find_if(bodies.begin(), bodies.end(), [&](auto& b) { return b.wrapper.get() == wrapper; });
                if (found == bodies.end()) {
                    found = std::find_if(bodies.begin(), bodies.end(), [](auto& b) { return !b.wrapper; });
                    auto* rigid = static_cast<RE::hkpRigidBody*>(wrapper->referencedObject.get());
                    if (found == bodies.end() || !rigid)
                        continue;
                    // Refuse unknown collision layers; don't mutate unrelated physics objects.
                    auto filter = rigid->collidable.broadPhaseHandle.collisionFilterInfo.filter;
                    if ((filter & 0x7f) != 56)
                        continue;
                    found->wrapper.reset(wrapper);
                    found->before = filter;
                }
                Write(*found, true);
            }
            const auto count = static_cast<std::size_t>(std::count_if(bodies.begin(), bodies.end(), [](auto& b) { return static_cast<bool>(b.wrapper); }));
            if (count != lastBodyCount) {
                SKSE::log::info("Hand physics tracked bodies={}", count);
                lastBodyCount = count;
            }
        }
    };
}

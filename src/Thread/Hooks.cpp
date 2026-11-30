#include "Hooks.h"

#include "HandCollision/SceneHands.h"
#include "ScenePlanck/ScenePlanck.h"
#include "Thread.h"
#include "Thread/Collision/CollisionHandler.h"
#include "Util/VRInputTrace.h"
#include <algorithm>
#include <chrono>
#include <cmath>

namespace Thread::Hooks
{
    namespace
    {
        struct FrameUpdateHook
        {
            static void Install()
            {
                auto& trampoline = SKSE::GetTrampoline();
                const auto address = REL::VariantID(35565, 36564, 0x5BAB10).address();
                const auto offset = REL::VariantOffset(0x748, AE_OFFSET(0xC26, 0xC38), 0x7EE).offset();

                original = trampoline.write_call<5>(address + offset, Thunk);
                logger::info("Installed frame hook");
            }

            static void Thunk()
            {
                static REL::Relocation<float*> deltaTime{ REL::VariantID(523660, 410199, 0x30C3A08) };
                const auto frameDelta = *deltaTime;
                SceneHands::Tick();
                ScenePlanck::Tick();
                if (REL::Module::IsVR())
                    VRInputTrace::Frame(false);
                if (REL::Module::IsVR()) {
                    static auto nextProbe = std::chrono::steady_clock::now();
                    static float maxMove = 0.0f, maxLook = 0.0f;
                    auto* player = RE::PlayerCharacter::GetSingleton();
                    auto* controls = RE::PlayerControls::GetSingleton();
                    if (player && controls && Collision::CollisionHandler::HasActor(player->GetFormID())) {
                        const auto& input = controls->data;
                        maxMove = std::max({ maxMove, std::abs(input.moveInputVec.x), std::abs(input.moveInputVec.y) });
                        maxLook = std::max({ maxLook, std::abs(input.lookInputVec.x), std::abs(input.lookInputVec.y) });
                        if (std::chrono::steady_clock::now() >= nextProbe) {
                            nextProbe = std::chrono::steady_clock::now() + std::chrono::seconds(1);
                            logger::info("[SLP_VR_MOVEMENT] mode={} move_axis_peak={} look_axis_peak={} player_xyz={},{},{} player_yaw={}",
                                Settings::iPOVModeVR, maxMove, maxLook, player->GetPositionX(), player->GetPositionY(), player->GetPositionZ(), player->GetAngleZ());
                            maxMove = 0.0f;
                            maxLook = 0.0f;
                        }
                    } else {
                        maxMove = 0.0f;
                        maxLook = 0.0f;
                    }
                }
                Instance::UpdateAnimations(frameDelta);
                original();
                if (REL::Module::IsVR())
                    VRInputTrace::Frame(true);
                if (!Util::IsGamePausedOrFrozen()) {
                    Thread::Interaction::NiSurface::Manager::OnFrameUpdate(frameDelta);
                }
            }

            static inline REL::Relocation<decltype(Thunk)> original;
        };

        struct DrawWeaponHook
        {
            static void Install()
            {
                REL::Relocation<std::uintptr_t> vtable{ RE::VTABLE_PlayerCharacter[0] };
                const auto slot = REL::Module::IsVR() ? 0xA8 : 0xA6;

                original = vtable.write_vfunc(slot, Thunk);
                logger::info("Installed player draw weapon hook");
            }

            // This is called when either a mod, or the player tries to unsheathe their weapon
            static void Thunk(RE::PlayerCharacter* a_player, bool a_draw)
            {
                if (!a_draw || !blockDraw.load(std::memory_order_relaxed)) {
                    original(a_player, a_draw);
                }
            }

            static inline std::atomic_bool blockDraw{ false };
            static inline REL::Relocation<decltype(Thunk)> original;
        };
    }

    void Install()
    {
        VRInputTrace::Install();
        FrameUpdateHook::Install();
        DrawWeaponHook::Install();
    }

    void SetWeaponDrawBlocked(bool a_blocked) noexcept
    {
        DrawWeaponHook::blockDraw.store(a_blocked, std::memory_order_relaxed);
    }
}

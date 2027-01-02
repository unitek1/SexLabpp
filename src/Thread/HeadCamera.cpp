#include "HeadCamera.h"
#include "Collision/CollisionHandler.h"
#include "HeadCamera/EyeAnchor.h"
#include "HeadCamera/OwnedRotation.h"
#include "HeadCamera/Plan.h"
#include "HeadCamera/VRInterfaces.h"
#include <Windows.h>
#include <atomic>

namespace Thread::HeadCamera
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        VRCamera::VrikInterface001* vrik{};
        std::atomic_bool enabled{};
        bool follow{}, overrideActive{}, turned{};
        RE::NiMatrix3 originalHead{}, writtenHead{};
        tilt::V eyeLocal{};
        struct Look
        {
            static bool Thunk(RE::PlayerInputHandler* self, RE::InputEvent* event)
            {
                if (enabled && event) {
                    auto* stick = event->AsThumbstickEvent();
                    if (stick && stick->QUserEvent() == "Look")
                        return false;
                }
                return original(self, event);
            }
            static inline REL::Relocation<decltype(Thunk)> original;
        };
        Clock::time_point warningAfter{}, retryAfter{}, last{};
        ownedRotation::Write owned;
        RE::NiPointer<RE::NiNode> room;
        RE::NiPointer<RE::NiAVObject> referenceBone;
        tilt::M reference{1.f};
        tilt::Q direction{};
        rotationSafety::MotionWatch motion;
        tilt::V Read(RE::NiPoint3 p) { return EyeAnchor::V(p); }
        tilt::T Read(const RE::NiTransform& t) { return EyeAnchor::T(t); }
        void WriteRotation(RE::NiMatrix3& dst, const tilt::M& rotation)
        {
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) dst.entry[i][j] = rotation[j][i];
        }
        void Apply(RE::NiNode* n, const tilt::T& transform)
        {
            const auto& pos = transform.pos;
            n->local.translate = { pos.x, pos.y, pos.z };
            n->local.scale = transform.scale;
            WriteRotation(n->local.rotate, transform.rot);
            RE::NiUpdateData data{};
            n->Update(data);
        }
        bool Foreground()
        {
            DWORD pid{};
            GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            return pid == GetCurrentProcessId();
        }
        bool Tracking()
        {
            return vrik && vrik->getSettingDouble("lockHmdToBody") == 1 &&
                   vrik->getSettingDouble("enableHead") == (Settings::bTrackHeadVR ? 1 : 0) && vrik->getSettingDouble("lockHeightToBody") == 1;
        }
        RE::NiAVObject* Head(RE::PlayerCharacter* p)
        {
            auto* root = p ? p->Get3D(false) : nullptr;
            return root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        }
        bool LivePivot(RE::NiAVObject* n, RE::NiNode* root, tilt::V& p)
        {
            p = {};
            for (int i = 0; n && n != root && i < 64; ++i, n = n->parent) {
                const auto t = Read(n->local);
                if (!rotationSafety::transform(t))
                    return false;
                p = tilt::point(t, p);
                if (n->parent == root)
                    return rotationSafety::finite(p);
            }
            return false;
        }
        void RestoreTracking()
        {
            if (!overrideActive) return;
            overrideActive = false;
            if (vrik->getSettingDouble("enableHead") == 0)
                vrik->setSettingDouble("enableHead", 1);
        }
        void RestoreHead()
        {
            if (!turned) return;
            turned = false;
            if (referenceBone && referenceBone->local.rotate == writtenHead) {
                referenceBone->local.rotate = originalHead;
                RE::NiUpdateData data{0.f, RE::NiUpdateData::Flag::kDirty};
                if (referenceBone->parent) referenceBone->Update(data);
            }
        }
        bool TurnHead(RE::NiAVObject* head, tilt::M tracking)
        {
            const auto rotation = Read(head->local).rot * HeadTurn(reference, tracking);
            if (!rotationSafety::rotation(rotation)) return false;
            originalHead = head->local.rotate;
            WriteRotation(writtenHead, rotation);
            head->local.rotate = writtenHead;
            turned = true;
            RE::NiUpdateData data{0.f, RE::NiUpdateData::Flag::kDirty};
            head->Update(data);
            return true;
        }
        bool Undo(RE::VR_NODE_DATA* n)
        {
            if (!owned.Pending())
                return true;
            tilt::V pivot{};
            if (!room || !n || n->RoomNode.get() != room.get() || !n->HmdNode || !LivePivot(n->HmdNode.get(), room.get(), pivot))
                return false;
            const auto parent = room->parent ? Read(room->parent->world) : tilt::T{};
            if (!rotationSafety::transform(parent))
                return false;
            tilt::T restore;
            const auto result = owned.PlanTracked(Read(room->local), pivot, restore);
            if (result != ownedRotation::Result::Ready) {
                if (Clock::now() >= warningAfter) {
                    logger::warn("[VR Tilt] removal deferred reason={}; previous write retained", static_cast<int>(result));
                    warningAfter = Clock::now() + std::chrono::seconds(3);
                }
                return false;
            }
            const auto expected = tilt::point(parent, tilt::point(restore, pivot));
            owned.Commit();
            Apply(room.get(), restore);
            const auto error = Read(n->HmdNode->world.translate) - expected;
            if (!rotationSafety::finite(error) || tilt::dot(error, error) > 1) {
                logger::warn("[VR Tilt] restore pivot error");
                return false;
            }
            return true;
        }
        void Stop()
        {
            enabled = false;
            RestoreTracking();
            RestoreHead();
            referenceBone.reset();
            last = {};
            motion.Reset();
            if (!owned.Pending())
                room.reset();
        }
        bool Requested()
        {
            return Settings::bEnableTiltVR && Settings::bHasVRIK &&
                (Settings::iPOVModeVR == 0 || Settings::iPOVModeVR == 1);
        }
        bool Eligible(RE::PlayerCharacter* p)
        {
            auto* ui = RE::UI::GetSingleton();
            return p && !p->IsDead() && p->Is3DLoaded() && ui && !ui->GameIsPaused() &&
                (!enabled || follow == Settings::bTrackHeadVR) &&
                Collision::CollisionHandler::HasActor(p->GetFormID()) && Foreground() && Tracking();
        }
        void Pre()
        {
            // Always unwind the last write before leaving first person or disabling tilt.
            const bool requested = Requested();
            if (!requested && !enabled && !owned.Pending()) return;
            RestoreTracking();
            RestoreHead();
            auto* p = RE::PlayerCharacter::GetSingleton();
            auto* n = p ? p->GetVRNodeData() : nullptr;
            if (owned.Pending() && n && n->RoomNode && n->RoomNode.get() != room.get()) {
                owned.Discard();
                Stop();
            }
            if (!Undo(n) || !requested || !n || !n->RoomNode || !n->HmdNode)
                return Stop();
            if (!Eligible(p)) {
                if (enabled) Stop();
                return;
            }
            if (!enabled) {
                const auto now = Clock::now();
                if (now < retryAfter) return;
                auto* head = Head(p);
                if (!head || !EyeAnchor::BindFrame(p, head, reference, eyeLocal)) {
                    retryAfter = now + std::chrono::seconds(1);
                    return;
                }
                referenceBone.reset(head);
                follow = Settings::bTrackHeadVR;
                room = n->RoomNode;
                enabled = true;
            }
            // Let VRIK evaluate the animation without baking headset motion into our basis.
            if (follow) {
                overrideActive = true;
                vrik->setSettingDouble("enableHead", 0);
                if (vrik->getSettingDouble("enableHead") != 0) Stop();
            }
        }
        void Post()
        {
            RestoreTracking();
            if (!enabled) return;
            auto* p = RE::PlayerCharacter::GetSingleton();
            auto* n = p ? p->GetVRNodeData() : nullptr;
            if (turned || owned.Pending() || !Requested() || !Eligible(p) ||
                !n || !n->HmdNode || !room || room.get() != n->RoomNode.get())
                return Stop();
            auto* head = Head(p);
            if (!head || head != referenceBone.get() || EyeAnchor::Under(head, room.get()) ||
                !EyeAnchor::Under(n->HmdNode.get(), room.get()))
                return Stop();
            const auto hmd = Read(n->HmdNode->world), hw = Read(head->world);
            if (!rotationSafety::transform(hw) || !rotationSafety::transform(hmd) || !motion.Observe(hmd.pos))
                return Stop();
            const auto now = Clock::now();
            const auto world = Read(room->world);
            const auto target = tilt::quaternion(hw.rot * reference);
            const bool first = last == Clock::time_point{};
            if (first) direction = tilt::quaternion(world.rot);
            const float dt = first ? .011f :
                std::clamp(std::chrono::duration<float>(now-last).count(), 0.f, .05f);
            last = now;
            direction = SmoothPose(direction, target, dt);
            const auto desired = tilt::matrix(direction);
            tilt::V pivot{};
            tilt::T written;
            const auto local = Read(room->local);
            const auto tracking = tilt::transpose(world.rot) * hmd.rot;
            if (!rotationSafety::rotation(tracking) || (follow && !TurnHead(head, tracking)))
                return Stop();
            const auto eye = tilt::point(follow ? Read(head->world) : hw, eyeLocal);
            if (!rotationSafety::finite(eye) || glm::length(eye - hw.pos) > 32.f || glm::length(eye - hmd.pos) > 64.f)
                return Stop();
            if (!Plan(world, local, hmd, desired, eye, pivot, written) || !owned.Arm(local, written, pivot))
                return Stop();
            Apply(room.get(), written);
            const auto out = Read(n->HmdNode->world);
            const auto error = glm::length(out.pos - eye);
            const auto angular = tilt::angle(tilt::quaternion(tilt::transpose(desired * tracking) * out.rot));
            if (!rotationSafety::transform(out) || error > 1.f || angular > .02f) {
                Undo(n);
                retryAfter = Clock::now() + std::chrono::seconds(1);
                logger::warn("[VR Tilt] output mismatch");
                return Stop();
            }
        }
    }
    void Initialize()
    {
        static bool installed{};
        if (installed || !REL::Module::IsVR())
            return;
        vrik = VRCamera::Acquire<VRCamera::VrikInterface001>("VRIK", 0xF2AFAEE6);
        auto* api = VRCamera::Acquire<poseHiggs::HiggsAPI>("HIGGS", 0xF9279A57);
        if (!vrik || vrik->getBuildNumber() < 80123 || !api || api->GetBuildNumber() < 1101000) {
            logger::warn("[VR Tilt] unavailable: requires VRIK 80123+ and HIGGS 1.10.10+");
            return;
        }
        installed = true;
        REL::Relocation<std::uintptr_t> look{ RE::VTABLE_LookHandler[0] };
        Look::original = look.write_vfunc(1, Look::Thunk);
        api->AddPreVrikPreHiggsCallback(Pre);
        api->AddPostVrikPostHiggsCallback(Post);
    }
    void Reset()
    {
        if (!REL::Module::IsVR()) return;
        auto* p = RE::PlayerCharacter::GetSingleton();
        Undo(p ? p->GetVRNodeData() : nullptr);
        owned.Discard();
        Stop();
        retryAfter = {};
    }
}

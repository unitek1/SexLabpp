#include "PoseTilt.h"
#include "Collision/CollisionHandler.h"
#include "GameForms.h"
#include "Interface/SceneHUD.h"
#include "PoseTilt/EyeAnchor.h"
#include "PoseTilt/HeadVisibility.h"
#include "PoseTilt/HandFrame.h"
#include "PoseTilt/LatePosePlan.h"
#include "PoseTilt/OwnedRotation.h"
#include "PoseTilt/PoseControls.h"
#include "PoseTilt/PositionStability.h"
#include "PoseTilt/ProbeHiggsAPI.h"
#include "PoseTilt/RealityGesture.h"
#include "PoseTilt/ReturnRecovery.h"
#include "PoseTilt/RotationSafety.h"
#include "PoseTilt/TrackingGate.h"
#include "PoseTilt/ViewTurn.h"
#include <Windows.h>
#include <mutex>

namespace Thread::PoseTilt
{
    namespace
    {
        using Clock = std::chrono::steady_clock;
        struct Config
        {
            bool enabled{}, gestures{ true };
            float max{ 180 }, smoothing{ .25f }, deadzone{ 8 };
            int key{ -1 }, virtualKey{};
        } config;
        bool installed{}, loaded{}, active{}, calibrated{}, fault{}, pending{}, recoveryRequested{};
        RE::NiPointer<RE::NiNode> room;
        RE::NiPointer<RE::NiAVObject> referenceBone;
        tilt::M reference{};
        tilt::Q filtered{};
        ownedRotation::Write owned;
        positionStability::State stability;
        trackingGate::State tracking;
        returnRecovery::State returning;
        poseControls::Toggle controls;
        rotationSafety::MotionWatch motion;
        Clock::time_point previous{}, recoveryAfter{}, warningAfter{};
        float frameDt{ .011f };
        std::atomic_bool realign{};
        std::mutex historyMutex;
        gestureHistory::History<> history;
        struct Answer
        {
            std::string original, resolved;
            float presses{};
            double time{};
        };
        std::array<Answer, 16> answers;
        std::size_t answerNext{};
        double Time() { return std::chrono::duration<double>(Clock::now().time_since_epoch()).count(); }
        tilt::V Read(RE::NiPoint3 p) { return { p.x, p.y, p.z }; }
        tilt::T Read(const RE::NiTransform& t) { return EyeAnchor::T(t); }
        void Write(RE::NiTransform& dst, const tilt::T& t)
        {
            dst.translate = { t.pos.x, t.pos.y, t.pos.z };
            dst.scale = t.scale;
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) dst.rotate.entry[i][j] = t.rot.e[i][j];
        }
        void Update(RE::NiNode* n)
        {
            RE::NiUpdateData data{};
            n->Update(data);
        }
        struct WandCorrection
        {
            RE::NiPointer<RE::NiNode> node;
            RE::NiNode* parent{};
            tilt::T original{}, written{};

            void Restore()
            {
                if (node && node->parent == parent) {
                    auto local = Read(node->local);
                    if (handFrame::Restore(local, original, written)) {
                        Write(node->local, local);
                        Update(node.get());
                    }
                }
                node.reset();
            }

            void Prepare(RE::NiNode* wand, tilt::V hmd, tilt::V eyeOffset, tilt::V heightDelta)
            {
                if (!wand->parent) return;
                original = Read(wand->local);
                parent = wand->parent;
                if (!handFrame::Plan(Read(parent->world), original, hmd, eyeOffset, filtered, written, heightDelta)) return;
                node.reset(wand);
                Write(wand->local, written);
                Update(wand);
            }

        };
        WandCorrection left, right;
        void RestoreWands()
        {
            left.Restore();
            right.Restore();
        }

        bool Session(RE::PlayerCharacter* p)
        {
            const int rank = p && GameForms::AnimatingFaction ? p->GetFactionRank(const_cast<RE::TESFaction*>(GameForms::AnimatingFaction), true) : -1;
            return loaded && p && !p->IsDead() && (rank == 1 || rank == 2);
        }
        bool Foreground()
        {
            DWORD pid{};
            GetWindowThreadProcessId(GetForegroundWindow(), &pid);
            return pid == GetCurrentProcessId();
        }
        bool Tracking()
        {
            return VRCamera::api && VRCamera::api->getSettingDouble("lockHmdToBody") == 1 &&
                   VRCamera::api->getSettingDouble("enableHead") == 0 && VRCamera::api->getSettingDouble("lockHeightToBody") == 1;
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
        void Reject(const char* reason)
        {
            if (!fault)
                logger::warn("[SLP_VR_POSE] suspended: {}; retry with toggle or POV change", reason);
            fault = true;
        }
        bool Undo()
        {
            if (!owned.Pending())
                return true;
            auto* p = RE::PlayerCharacter::GetSingleton();
            auto* n = p ? p->GetVRNodeData() : nullptr;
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
                    logger::warn("[SLP_VR_POSE] removal deferred reason={}; previous write retained", static_cast<int>(result));
                    warningAfter = Clock::now() + std::chrono::seconds(3);
                }
                return false;
            }
            const auto expected = tilt::point(parent, tilt::point(restore, pivot));
            Write(room->local, restore);
            owned.Commit();
            Update(room.get());
            const auto error = Read(n->HmdNode->world.translate) - expected;
            if (!rotationSafety::finite(error) || tilt::dot(error, error) > 1) {
                Reject("restore pivot error");
                return false;
            }
            return true;
        }
        void Stop()
        {
            active = false;
            pending = false;
            filtered = {};
            motion.Reset();
            ViewTurn::Reset();
            if (!owned.Pending())
                room.reset();
        }
        bool Recover(const char* reason)
        {
            if (recoveryRequested || Clock::now() < recoveryAfter)
                return false;
            recoveryRequested = true;
            recoveryAfter = Clock::now() + std::chrono::seconds(3);
            SKSE::ModCallbackEvent event{ "SLVR_CameraRecover", reason, 0, nullptr };
            SKSE::GetModCallbackEventSource()->SendEvent(&event);
            return true;
        }
        int VirtualKey(int scan)
        {
            if (scan <= 0) return 0;
            const auto extended = scan & 0x80 ? (scan & 0x7f) | 0xe000 : scan;
            return MapVirtualKeyW(extended, MAPVK_VSC_TO_VK_EX);
        }
        void SettingsSnapshot()
        {
            std::scoped_lock lock(Settings::vrPoseMutex);
            const bool wasEnabled = config.enabled;
            const int oldKey = config.key;
            config.enabled = Settings::bVRPoseEnabled;
            config.gestures = Settings::bVRPoseRealityGestures;
            auto bound = [](float v, float fallback, float lo, float hi) { return std::isfinite(v) ? std::clamp(v, lo, hi) : fallback; };
            config.max = bound(Settings::fVRPoseMaxTiltDegrees, 180, 0, 180);
            config.smoothing = bound(Settings::fVRPoseSmoothingSeconds, .25f, 0, 3);
            config.deadzone = bound(Settings::fVRPoseDeadzoneDegrees, 8, 0, 45);
            config.key = std::clamp(Settings::iVRPoseToggleKey, -1, 255);
            if (wasEnabled != config.enabled) {
                controls.Reset();
                stability.ManualRetry();
                tracking.Reset();
                fault = false;
            }
            if (oldKey != config.key || wasEnabled != config.enabled) {
                config.virtualKey = VirtualKey(config.key);
                controls.Rebind(config.virtualKey && (GetAsyncKeyState(config.virtualKey) & 0x8000) != 0);
            }
        }
        void SampleHands(RE::PlayerCharacter* p)
        {
            auto* n = p ? p->GetVRNodeData() : nullptr;
            if (!n || !n->RoomNode || !n->HmdNode || !n->LeftWandNode || !n->RightWandNode)
                return;
            gestureHistory::Sample s;
            s.time = Time();
            const auto roomWorld = Read(n->RoomNode->world);
            const auto hmdWorld = Read(n->HmdNode->world);
            if (rotationSafety::transform(roomWorld) && rotationSafety::transform(hmdWorld) &&
                LivePivot(n->LeftWandNode.get(), n->RoomNode.get(), s.left) && LivePivot(n->RightWandNode.get(), n->RoomNode.get(), s.right) &&
                LivePivot(n->HmdNode.get(), n->RoomNode.get(), s.headset)) {
                std::scoped_lock lock(historyMutex);
                s.room = roomWorld.rot;
                s.hmd = hmdWorld.rot;
                history.Push(s);
            }
        }
        void Pre()
        {
            RestoreWands();
            SettingsSnapshot();
            pending = false;
            const auto now = Clock::now();
            frameDt = previous.time_since_epoch().count() ? std::clamp(std::chrono::duration<float>(now - previous).count(), .0001f, .1f) : .011f;
            previous = now;
            auto* p = RE::PlayerCharacter::GetSingleton();
            auto* ui = RE::UI::GetSingleton();
            const bool session = Session(p);
            const int mode = Settings::iPOVModeVR;
            const bool entered = returning.Mode(session, mode);
            const int key = config.virtualKey;
            const bool foreground = Foreground();
            const auto change = controls.Tick(config.enabled && key && (GetAsyncKeyState(key) & 0x8000) != 0, foreground, session);
            if (change == poseControls::Change::On)
                returning.ManualRetry(mode);
            if (entered || change == poseControls::Change::On) {
                stability.ManualRetry();
                tracking.Reset();
                recoveryRequested = false;
                recoveryAfter = {};
                fault = false;
            }
            if (change != poseControls::Change::None)
                logger::info("[SLP_VR_POSE] toggle={}", !controls.Suppressed());
            auto* n = p ? p->GetVRNodeData() : nullptr;
            if (owned.Pending() && room && n && n->RoomNode && n->RoomNode.get() != room.get()) {
                owned.Discard();
                room.reset();
                Stop();
                calibrated = false;
            }
            const bool restored = Undo();
            if (restored && config.enabled && config.gestures)
                SampleHands(p);
            ViewTurn::eligible = false;
            if (!session) {
                stability.Reset();
                tracking.Reset();
                returning.Reset();
                recoveryRequested = false;
                fault = false;
            }
            const bool eligible = config.enabled && loaded && p && p->Is3DLoaded() && !p->IsDead() && ui && !ui->GameIsPaused() && foreground;
            if (!eligible || controls.Suppressed() || (session && !returnRecovery::FirstPerson(Settings::iPOVModeVR)) || !restored) {
                tracking.Reset();
                stability.Transition();
                Stop();
                return;
            }
            if (realign.exchange(false)) {
                Stop();
                fault = false;
                stability.Alignment();
                tracking.Reset();
                recoveryRequested = false;
            }
            auto* head = Head(p);
            if (!n || !n->RoomNode || !n->HmdNode || !n->LeftWandNode || !n->RightWandNode || !head) {
                Stop();
                return;
            }
            const bool registered = Collision::CollisionHandler::HasActor(p->GetFormID());
            EyeAnchor::Tick(p, head, Read(n->HmdNode->world), frameDt, session || registered);
            tilt::M bind{};
            const bool bound = EyeAnchor::BindFrame(bind);
            if (bound) {
                reference = bind;
                referenceBone.reset(head);
                calibrated = true;
            }
            if (!session) {
                Stop();
                if (registered || EyeAnchor::Under(head, n->RoomNode.get()))
                    return;
                const auto hw = Read(head->world), rw = Read(n->RoomNode->world);
                if (!rotationSafety::transform(hw) || !rotationSafety::transform(rw))
                    return;
                if (!bound)
                    reference = viewFrame::Calibrate(rotationSafety::clean(hw.rot), rotationSafety::clean(rw.rot));
                referenceBone.reset(head);
                calibrated = true;
                return;
            }
            if (!registered || fault) {
                tracking.Reset();
                stability.Transition();
                Stop();
                return;
            }
            const auto decision = tracking.Observe(Tracking(), frameDt);
            if (decision != trackingGate::Decision::Ready) {
                stability.Transition();
                Stop();
                if (decision == trackingGate::Decision::Recover)
                    Recover("tracking");
                return;
            }
            recoveryRequested = false;
            if (!calibrated || referenceBone.get() != head || EyeAnchor::Under(head, n->RoomNode.get()) ||
                !EyeAnchor::Under(n->HmdNode.get(), n->RoomNode.get()) || !EyeAnchor::Under(n->LeftWandNode.get(), n->RoomNode.get()) ||
                !EyeAnchor::Under(n->RightWandNode.get(), n->RoomNode.get())) {
                Stop();
                return;
            }
            if (!active) {
                room = n->RoomNode;
                filtered = {};
            }
            if (room.get() != n->RoomNode.get()) {
                Stop();
                return;
            }
            ViewTurn::eligible = active && ViewTurn::MenuFree();
            pending = true;
            // Give arm IK the previous completed tilt before the late camera pass.
            // Keep HMD, room and gesture samples in the original tracking space.
            if (active && mode == 0 && n->LeftWandNode.get() != n->RightWandNode.get() &&
                VRCamera::api->getSettingDouble("enableInteractiveHands") == 0) {
                const bool trackLeft = VRCamera::api->getSettingDouble("enableLeftArm") == 1;
                const bool trackRight = VRCamera::api->getSettingDouble("enableRightArm") == 1;
                if (!trackLeft && !trackRight)
                    return;
                const auto hmd = Read(n->HmdNode->world.translate);
                tilt::V eye{}, offset{};
                if (EyeAnchor::Resolve(eye) && tilt::dot(eye - hmd, eye - hmd) <= 1024.f)
                    offset = eye - hmd;
                const auto delta = handFrame::HeightDelta(filtered, [] {
                    return VRCamera::api->getCameraOffsettingAmount().z;
                });
                if (trackLeft)
                    left.Prepare(n->LeftWandNode.get(), hmd, offset, delta);
                if (trackRight)
                    right.Prepare(n->RightWandNode.get(), hmd, offset, delta);
            }
        }
        void Post()
        {
            // The room transform will now rotate the wands along with the HMD.
            RestoreWands();
            auto* p = RE::PlayerCharacter::GetSingleton();
            struct Visibility
            {
                RE::PlayerCharacter* player;
                ~Visibility() { HeadVisibility::FinalDistance(player, config.enabled && loaded && Session(player) && returnRecovery::FirstPerson(Settings::iPOVModeVR)); }
            } visibility{ p };
            if (pending) {
                pending = false;
                auto* ui = RE::UI::GetSingleton();
                auto* n = p ? p->GetVRNodeData() : nullptr;
                auto* head = Head(p);
                if (!Session(p) || !p->Is3DLoaded() || !ui || ui->GameIsPaused() || !Foreground() || !returnRecovery::FirstPerson(Settings::iPOVModeVR) ||
                    controls.Suppressed() || !n || !n->HmdNode || n->RoomNode.get() != room.get() || head != referenceBone.get()) {
                    Stop();
                    return;
                }
                if (!Tracking()) {
                    stability.Transition();
                    tracking.Observe(false, 0);
                    Stop();
                    return;
                }
                const auto base = Read(room->world), local = Read(room->local), hmd = Read(n->HmdNode->world), hw = Read(head->world);
                const auto parent = room->parent ? Read(room->parent->world) : tilt::T{};
                if (!rotationSafety::transform(base) || !rotationSafety::transform(local) || !rotationSafety::transform(hmd) ||
                    !rotationSafety::transform(hw) || !rotationSafety::transform(parent)) {
                    Reject("invalid transform");
                    Stop();
                    return;
                }
                EyeAnchor::Tick(p, head, hmd, 0, true);
                tilt::M bind{};
                if (EyeAnchor::BindFrame(bind))
                    reference = bind;
                tilt::V eye{};
                const bool haveEye = EyeAnchor::Resolve(eye);
                const bool bridge = haveEye && returning.CanBridge(hmd.pos, hw.pos, 128);
                eyeMath::Plan eyePlan;
                const auto eyeResult = haveEye ? eyeMath::Correction(hmd.pos, eye, parent, bridge ? 128.f : 32.f, eyePlan) : eyeMath::Result::Invalid;
                positionStability::Config limits;
                if (bridge && (eyeResult == eyeMath::Result::Apply || eyeResult == eyeMath::Result::Unchanged))
                    limits.limit = 128;
                const auto decision = stability.Observe(hmd.pos, hw.pos, frameDt, limits);
                if (decision == positionStability::Action::HardFault) {
                    Reject("position jump");
                    Stop();
                    return;
                }
                if (decision == positionStability::Action::RequestRecovery) {
                    Stop();
                    stability.RecoveryDispatched(!owned.Pending() && Recover("distance"));
                    return;
                }
                if (decision != positionStability::Action::Apply) {
                    Stop();
                    return;
                }
                const bool starting = !active;
                if (starting) {
                    active = true;
                    motion.Reset();
                }
                tilt::Q nextRotation;
                if (!latePose::Plan(hw.rot, reference, ViewTurn::Step(frameDt), base.rot, filtered, starting, frameDt, config.smoothing, config.deadzone, config.max, nextRotation) || !motion.Observe(hmd.pos)) {
                    Reject("rotation or motion");
                    Stop();
                    return;
                }
                filtered = nextRotation;
                const auto pivot = tilt::inversePoint(base, hmd.pos);
                const auto rotation = rotationSafety::clean(base.rot);
                const auto correction = tilt::transpose(rotation) * tilt::matrix(filtered) * rotation;
                if (!rotationSafety::finite(pivot)) {
                    Reject("pivot");
                    Stop();
                    return;
                }
                if (eyeResult != eyeMath::Result::Apply)
                    eyePlan = {};
                auto written = rotationSafety::stableAround(local, pivot, correction);
                written.pos = written.pos + eyePlan.parentDelta;
                if (!owned.Arm(local, written, pivot, eyePlan.parentDelta)) {
                    Reject("write ownership");
                    Stop();
                    return;
                }
                Write(room->local, written);
                Update(room.get());
                const auto output = Read(n->HmdNode->world);
                const auto error = output.pos - hmd.pos - eyePlan.worldDelta;
                if (!rotationSafety::transform(output) || !rotationSafety::finite(error) || tilt::dot(error, error) > 1 || !motion.Observe(output.pos)) {
                    Reject("output pivot");
                    Undo();
                    Stop();
                    return;
                }
            }
        }
        struct GestureSink final : RE::BSTEventSink<SKSE::ModCallbackEvent>
        {
            RE::BSEventNotifyControl ProcessEvent(const SKSE::ModCallbackEvent* e, RE::BSTEventSource<SKSE::ModCallbackEvent>*) override
            {
                if (!e)
                    return RE::BSEventNotifyControl::kContinue;
                if (e->eventName == "SLVR_CameraAlign")
                    realign = true;
                const std::string_view name = e->eventName.c_str() ? e->eventName.c_str() : "";
                if (realityGesture::DirectionEvent(name)) {
                    std::scoped_lock lock(historyMutex);
                    const double now = Time();
                    const auto result = realityGesture::Resolve(history, now, name[5] == 'R');
                    answers[answerNext] = { std::string(name), result.valid ? std::string(name.substr(0, 7)) + result.direction : std::string(name), e->numArg, now };
                    answerNext = (answerNext + 1) % answers.size();
                }
                return RE::BSEventNotifyControl::kContinue;
            }
        } gestureSink;
    }
    std::string ResolveGesture(std::string original, float presses)
    {
        bool gestures;
        {
            std::scoped_lock lock(Settings::vrPoseMutex);
            gestures = Settings::bVRPoseEnabled && Settings::bVRPoseRealityGestures;
        }
        if (!REL::Module::IsVR() || !gestures || !realityGesture::DirectionEvent(original))
            return original;
        std::scoped_lock lock(historyMutex);
        const double now = Time();
        for (std::size_t i = 0; i < answers.size(); ++i) {
            auto& a = answers[(answerNext + answers.size() - 1 - i) % answers.size()];
            if (a.original == original && a.presses == presses && now >= a.time && now - a.time < 1) {
                auto result = a.resolved;
                a.original.clear();
                return result;
            }
        }
        return original;
    }
    void Initialize()
    {
        if (!REL::Module::IsVR() || installed)
            return;
        VRCamera::Acquire();
        struct Message
        {
            void* (*get)(unsigned int) = nullptr;
        } message;
        SKSE::GetMessagingInterface()->Dispatch(0xF9279A57, &message, sizeof(Message*), "HIGGS");
        auto* api = message.get ? static_cast<probe::HiggsAPI*>(message.get(1)) : nullptr;
        if (!VRCamera::api || !api || api->GetBuildNumber() < 1101000) {
            logger::warn("[SLP_VR_POSE] VRIK/HIGGS >=1.10.10 unavailable; tilt inactive");
            return;
        }
        ViewTurn::Install();
        api->AddPreVrikPreHiggsCallback(Pre);
        api->AddPostVrikPostHiggsCallback(Post);
        SKSE::GetModCallbackEventSource()->AddEventSink(&gestureSink);
        installed = true;
        logger::info("[SLP_VR_POSE] optional tilt callbacks registered; enabled through Settings.yaml/MCM");
    }
    void OnLoadBoundary(bool ready)
    {
        if (!REL::Module::IsVR())
            return;
        loaded = false;
        RestoreWands();
        Undo();
        owned.Discard();
        Stop();
        HeadVisibility::Reset();
        EyeAnchor::Clear();
        referenceBone.reset();
        calibrated = false;
        fault = false;
        stability.Reset();
        tracking.Reset();
        returning.Reset();
        controls.Reset();
        recoveryRequested = false;
        recoveryAfter = {};
        previous = {};
        realign = false;
        {
            std::scoped_lock lock(historyMutex);
            history.Clear();
            answers = {};
            answerNext = 0;
        }
        loaded = ready;
    }
}

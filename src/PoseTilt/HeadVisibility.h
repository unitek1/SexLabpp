#pragma once
#include "HeadDistancePolicy.h"
#include "Util/VRCamera.h"
#include <chrono>
#include <vector>
namespace HeadVisibility
{
    struct Owned
    {
        RE::NiPointer<RE::NiAVObject> node;
        bool culled;
    };
    inline std::vector<Owned> owned;
    inline bool enabled = true, distanceEnabled = true;
    inline double distanceHysteresis = 1;
    inline headDistance::State distanceState;
    inline std::chrono::steady_clock::time_point nextDistanceLog{};
    inline void Restore(bool trace = true)
    {
        for (auto& o : owned) o.node->SetAppCulled(o.culled);
        if (trace && !owned.empty())
            logger::info("[SLP_VR_HEAD_HIDE] restored {} render groups", owned.size());
        owned.clear();
    }
    inline bool HeadSlot(unsigned i) { return i == 0 || i == 1 || i == 11 || i == 12 || i == 13 || i == 14 || i == 25; }
    inline void SetHidden(RE::PlayerCharacter* p, bool hide, bool trace = true)
    {
        if (!hide || !p || !p->Is3DLoaded()) {
            Restore(trace);
            return;
        }
        std::vector<RE::NiAVObject*> selected;
        auto* root = p->Get3D(false);
        auto add = [&](RE::NiAVObject* n) {
            if (!n || n == root)
                return;
            const std::string_view name = n->name.c_str() ? n->name.c_str() : "";
            if (name == "NPC Head [Head]" || name == "NPC Neck [Neck]" || name.starts_with("NPC Spine") || name.starts_with("CME "))
                return;
            if (std::find(selected.begin(), selected.end(), n) == selected.end())
                selected.push_back(n);
        };
        add(p->GetFaceNodeSkinned());
        const auto biped = p->GetBiped(false);
        if (biped)
            for (unsigned i = 0; i < 42; ++i)
                if (HeadSlot(i)) {
                    auto* n = biped->objects[i].partClone.get();
                    bool shared = false;
                    for (unsigned j = 0; n && j < 42; ++j)
                        if (!HeadSlot(j) && biped->objects[j].partClone.get() == n) {
                            shared = true;
                            break;
                        }
                    if (!shared)
                        add(n);
                }
        for (auto it = owned.begin(); it != owned.end();) {
            if (std::find(selected.begin(), selected.end(), it->node.get()) == selected.end()) {
                it->node->SetAppCulled(it->culled);
                it = owned.erase(it);
            } else
                ++it;
        }
        for (auto* n : selected) {
            const auto it = std::find_if(owned.begin(), owned.end(), [&](auto& o) { return o.node.get() == n; });
            if (it == owned.end()) {
                owned.push_back({ RE::NiPointer<RE::NiAVObject>(n), n->GetAppCulled() });
                if (trace)
                    logger::info("[SLP_VR_HEAD_HIDE] hide render group={} originally_culled={}", n->name.c_str(), n->GetAppCulled());
            }
            n->SetAppCulled(true);
        }
    }
    inline void Tick(RE::PlayerCharacter* p, bool hide) { SetHidden(p, enabled && hide, !distanceEnabled || enabled); }
    inline void Reset()
    {
        distanceState.Reset();
        Restore();
        nextDistanceLog = {};
    }
    inline void FinalDistance(RE::PlayerCharacter* p, bool eligible)
    {
        if (enabled) {
            distanceState.Reset();
            return;
        }  // Explicit legacy always-hide remains available.
        const bool wasHidden = distanceState.Hidden();
        if (!distanceEnabled || !eligible || !p || !p->Is3DLoaded()) {
            distanceState.Reset();
            Restore(false);
            if (wasHidden)
                logger::info("[SLP_VR_HEAD_DISTANCE] hidden=false reason=context_end_or_mode_change");
            return;
        }
        auto* ui = RE::UI::GetSingleton();
        // The last rendered visibility remains owned while paused. Pre may release it,
        // so reassert only a previous distance decision; never evaluate stale positions.
        if (ui && ui->GameIsPaused()) {
            SetHidden(p, wasHidden, false);
            return;
        }
        auto* nodes = p->GetVRNodeData();
        auto* root = p->Get3D(false);
        auto* head = root ? root->GetObjectByName("NPC Head [Head]") : nullptr;
        const double threshold = VRCamera::api ? VRCamera::api->getSettingDouble("hidePlayerHeadDistance") : Settings::fDistHideHeadVR;
        double distance = -1;
        if (nodes && nodes->HmdNode && head) {
            const auto delta = nodes->HmdNode->world.translate - head->world.translate;
            distance = std::sqrt(static_cast<double>(delta.x) * delta.x + static_cast<double>(delta.y) * delta.y + static_cast<double>(delta.z) * delta.z);
        }
        const bool hide = distanceState.Update(true, distance, threshold, distanceHysteresis);
        SetHidden(p, hide, false);
        const auto now = std::chrono::steady_clock::now();
        if (wasHidden != hide || now >= nextDistanceLog) {
            nextDistanceLog = now + std::chrono::seconds(1);
            logger::info("[SLP_VR_HEAD_DISTANCE] phase=final_post_higgs distance={} threshold={} hysteresis={} hidden={} groups={} headIK={} source={}; render_only_no_VRIK_writes=true", distance, threshold, distanceHysteresis, hide, owned.size(), VRCamera::api ? VRCamera::api->getSettingDouble("enableHead") : -1, VRCamera::api ? "VRIK_hidePlayerHeadDistance" : "PPlus_fallback");
        }
    }

}

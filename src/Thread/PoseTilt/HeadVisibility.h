#pragma once
#include "HeadDistancePolicy.h"
#include "Vrik.h"
#include <array>
#include <vector>
namespace HeadVisibility
{
    struct Owned
    {
        RE::NiPointer<RE::NiAVObject> node;
        bool culled;
    };
    inline std::vector<Owned> owned;
    inline headDistance::State distanceState;
    inline void Restore()
    {
        for (auto& o : owned) o.node->SetAppCulled(o.culled);
        owned.clear();
    }
    inline constexpr std::array headSlots{ 0u, 1u, 11u, 12u, 13u, 14u, 25u };
    inline void SetHidden(RE::PlayerCharacter* p, bool hide)
    {
        if (!hide || !p || !p->Is3DLoaded()) {
            Restore();
            return;
        }
        std::array<RE::NiAVObject*, headSlots.size() + 1> selected{};
        auto end = selected.begin();
        auto* root = p->Get3D(false);
        auto add = [&](RE::NiAVObject* n) {
            if (!n || n == root)
                return;
            const std::string_view name = n->name.c_str() ? n->name.c_str() : "";
            if (name == "NPC Head [Head]" || name == "NPC Neck [Neck]" || name.starts_with("NPC Spine") || name.starts_with("CME "))
                return;
            if (std::find(selected.begin(), end, n) == end)
                *end++ = n;
        };
        add(p->GetFaceNodeSkinned());
        const auto biped = p->GetBiped(false);
        if (biped)
            for (unsigned i : headSlots) {
                auto* n = biped->objects[i].partClone.get();
                bool shared = false;
                for (unsigned j = 0; n && j < 42; ++j)
                    if (biped->objects[j].partClone.get() == n && std::ranges::find(headSlots, j) == headSlots.end()) {
                        shared = true;
                        break;
                    }
                if (!shared)
                    add(n);
            }
        for (auto it = owned.begin(); it != owned.end();) {
            if (std::find(selected.begin(), end, it->node.get()) == end) {
                it->node->SetAppCulled(it->culled);
                it = owned.erase(it);
            } else
                ++it;
        }
        for (auto entry = selected.begin(); entry != end; ++entry) {
            auto* n = *entry;
            const auto it = std::find_if(owned.begin(), owned.end(), [&](auto& o) { return o.node.get() == n; });
            if (it == owned.end()) {
                owned.push_back({ RE::NiPointer<RE::NiAVObject>(n), n->GetAppCulled() });
            }
            n->SetAppCulled(true);
        }
    }
    inline void Reset()
    {
        distanceState.Reset();
        Restore();
    }
    inline void FinalDistance(RE::PlayerCharacter* p, bool eligible)
    {
        const bool wasHidden = distanceState.Hidden();
        if (!eligible || !p || !p->Is3DLoaded()) {
            distanceState.Reset();
            Restore();
            return;
        }
        auto* ui = RE::UI::GetSingleton();
        // Reuse the last distance decision while tracking is paused.
        if (ui && ui->GameIsPaused()) {
            SetHidden(p, wasHidden);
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
        const bool hide = distanceState.Update(true, distance, threshold, 1.0);
        SetHidden(p, hide);
    }
}

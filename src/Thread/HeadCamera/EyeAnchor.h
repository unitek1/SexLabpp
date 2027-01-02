#pragma once
#include "TiltMath.h"
#include <array>
namespace EyeAnchor
{
    inline tilt::V V(RE::NiPoint3 p) { return { p.x, p.y, p.z }; }
    inline tilt::T T(const RE::NiTransform& t)
    {
        tilt::T r;
        r.pos = V(t.translate);
        r.scale = t.scale;
        // NiMatrix3 is indexed by row first, GLM by column first.
        for (int i = 0; i < 3; ++i)
            for (int j = 0; j < 3; ++j) r.rot[j][i] = t.rotate.entry[i][j];
        return r;
    }
    inline bool Under(RE::NiAVObject* n, RE::NiAVObject* root)
    {
        for (int i = 0; n && i < 64; ++i, n = n->parent)
            if (n == root)
                return true;
        return false;
    }
    inline bool EyeShader(RE::BSGeometry* g)
    {
        auto prop = g->GetGeometryRuntimeData().shaderProperty;
        return prop && prop->GetBaseMaterial() && prop->GetBaseMaterial()->GetFeature() == RE::BSShaderMaterial::Feature::kEye;
    }
    // A single combined mesh or two separate eyes. Reject ambiguous matches.
    struct EyeMeshes
    {
        std::array<RE::BSGeometry*, 2> shapes{};
        unsigned count{};
        int budget = 512;

        void Gather(RE::NiAVObject* node, bool filter, int depth = 0)
        {
            if (!node || depth >= 64 || count > shapes.size() || budget-- <= 0) return;
            if (auto* g = node->AsGeometry(); g && (!filter || EyeShader(g))) {
                if (count < shapes.size()) shapes[count] = g;
                ++count;
            }
            if (auto* n = node->AsNode())
                for (const auto& child : n->GetChildren()) Gather(child.get(), filter, depth + 1);
        }
    };
    // Read the authored Head-to-view basis only on activation.
    inline bool BindFrame(RE::PlayerCharacter* player, RE::NiAVObject* head, tilt::M& frame, tilt::V& midpoint)
    {
        auto* face = player->GetFaceNodeSkinned();
        if (!face) return false;
        auto* npc = player->GetActorBase();
        auto* eyes = npc ? npc->GetCurrentHeadPartByType(RE::BGSHeadPart::HeadPartType::kEyes) : nullptr;
        auto* id = eyes ? eyes->GetFormEditorID() : nullptr;
        auto* group = id && *id ? face->GetObjectByName(id) : nullptr;
        EyeMeshes eyesFound;
        eyesFound.Gather(group, false);
        if (!eyesFound.count) eyesFound.Gather(face, true);
        if (eyesFound.budget <= 0 || !eyesFound.count || eyesFound.count > eyesFound.shapes.size()) return false;
        // Skin bounds are bone-local. A combined mesh has one enclosing sphere.
        tilt::V sum{0.f};
        for (unsigned i = 0; i < eyesFound.count; ++i) {
            auto* shape = eyesFound.shapes[i];
            auto skin = shape->GetGeometryRuntimeData().skinInstance;
            if (!skin || !skin->skinData || !skin->bones)
                return false;
            auto* data = skin->skinData.get();
            const auto count = data->GetBoneCount();
            if (count != 1 || skin->bones[0] != head || !data->GetBoneDataAddress(0))
                return false;
            const auto bind = T(data->GetBoneDataSkinToBone(0));
            if (!rotationSafety::transform(bind))
                return false;
            if (i && tilt::angle(tilt::quaternion(tilt::transpose(frame) * bind.rot)) > .0174533f)
                return false;
            const auto& bounds = data->GetBoneDataBound(0);
            const auto center = V(bounds.center);
            if (!rotationSafety::finite(center) || glm::length(center) > 32.f ||
                !std::isfinite(bounds.radius) || bounds.radius <= 0.f || bounds.radius > 32.f)
                return false;
            sum += center;
            frame = bind.rot;
        }
        midpoint = sum / static_cast<float>(eyesFound.count);
        return true;
    }
}

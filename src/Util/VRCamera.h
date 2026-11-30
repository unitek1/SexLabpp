#pragma once
#include "VrikInterface001.h"

namespace VRCamera
{
    inline vrikPluginApi::IVrikInterface001* api{};

    inline void Acquire()
    {
        if (!REL::Module::IsVR() || api)
            return;
        struct Message
        {
            void* (*getAPI)(unsigned int) = nullptr;
        } message;
        // The published VRIK SDK uses sizeof(Message*) for this handshake.
        SKSE::GetMessagingInterface()->Dispatch(0xF2AFAEE6, &message, sizeof(Message*), "VRIK");
        if (message.getAPI)
            api = static_cast<vrikPluginApi::IVrikInterface001*>(message.getAPI(1));
        if (api && api->getBuildNumber() < 80123)
            api = nullptr;
        logger::info("[SLP_VR_CAMERA] VRIK native placement bridge available={}", api != nullptr);
    }

    inline bool PlaceBody(RE::Actor* actor, const RE::NiPoint3& target, float yawRadians)
    {
        if (!REL::Module::IsVR() || !api || !Settings::bHasVRIK || !actor->IsPlayerRef())
            return false;
        const double yaw = std::fmod(yawRadians * 57.29577951308232 + 360.0, 360.0);
        const bool changed = api->getSettingDouble("lockPosition") != 2 ||
                             std::abs(api->getSettingDouble("lockPositionX") - target.x) > 0.001 ||
                             std::abs(api->getSettingDouble("lockPositionY") - target.y) > 0.001 ||
                             std::abs(api->getSettingDouble("lockPositionZ") - target.z) > 0.001 ||
                             std::abs(std::remainder(api->getSettingDouble("lockRotationAngle") - yaw, 360.0)) > 0.001;
        if (changed) {
            api->setSettingDouble("lockPositionX", target.x);
            api->setSettingDouble("lockPositionY", target.y);
            api->setSettingDouble("lockPositionZ", target.z);
            api->setSettingDouble("lockRotationAngle", yaw);
            api->setSettingDouble("lockRotation", 1);
            api->setSettingDouble("lockPosition", 2);
            logger::info("[SLP_VR_CAMERA] body_anchor mode={} xyz={},{},{} yaw={} engine_player_position_unchanged=true",
                Settings::iPOVModeVR, target.x, target.y, target.z, yaw);
        }
        // VRIK holds the visual body. Do not teleport the physical player/camera root.
        return true;
    }
}

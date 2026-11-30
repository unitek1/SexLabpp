#pragma once
#include <atomic>
#include <cstdint>
#include <mutex>
namespace SceneOptions
{
    struct Config
    {
        int handTracking = 1;
        bool suppressPlanck = true;
        bool suppressHiggs = true;
    };
    inline std::mutex settingsMutex;
    // Readers take one snapshot only after a setting/load changes this revision.
    inline std::atomic<std::uint64_t> revision{ 0 };
    inline void Changed() { revision.fetch_add(1, std::memory_order_release); }
    inline Config Get()
    {
        std::scoped_lock lock(settingsMutex);
        return { Settings::iTrackHandsVR, Settings::bVRSuppressPLANCK, Settings::bVRSuppressHIGGSHands };
    }
    inline void LogStartup()
    {
        const auto c = Get();
        logger::info("[SLP_VR_SCENE_OPTIONS] build=0.2.0 source=Settings.yaml hand_tracking={} suppress_planck={} suppress_higgs={}; MCM=true no_scene_options_ini=true", c.handTracking, c.suppressPlanck, c.suppressHiggs);
    }
}

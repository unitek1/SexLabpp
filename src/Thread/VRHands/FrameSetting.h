#pragma once
#include <cmath>
namespace Thread::VRHands
{
    struct FrameSetting
    {
        const char* name;
        double target = 1;
        double before{};
        bool owned{};
        template <class API> void Apply(API& api)
        {
            before = api.getSettingDouble(name);
            owned = std::isfinite(before) && before != target;
            if (owned) api.setSettingDouble(name, target);
        }
        template <class API> void Restore(API& api)
        {
            if (owned && api.getSettingDouble(name) == target) api.setSettingDouble(name, before);
            owned = false;
        }
    };
}

#pragma once
namespace Thread::VRHands
{
    struct VrikApi
    {
        virtual unsigned int getBuildNumber() = 0;
        virtual double getSettingDouble(const char*) = 0;
        virtual void setSettingDouble(const char*, double) = 0;
    };
}

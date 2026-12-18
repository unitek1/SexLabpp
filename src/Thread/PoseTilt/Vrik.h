#pragma once
namespace VRCamera
{
    struct Reader {
        virtual unsigned int getBuildNumber() = 0;
        virtual double getSettingDouble(const char*) = 0;
    };
    inline Reader* api{};
    inline void Acquire()
    {
        struct Message { void* (*get)(unsigned int) = nullptr; } message;
        SKSE::GetMessagingInterface()->Dispatch(0xF2AFAEE6, &message, sizeof(Message*), "VRIK");
        api = message.get ? static_cast<Reader*>(message.get(1)) : nullptr;
        if (api && api->getBuildNumber() < 80123) api = nullptr;
    }
}

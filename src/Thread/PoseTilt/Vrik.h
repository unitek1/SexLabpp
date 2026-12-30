#pragma once
namespace VRCamera
{
    struct Reader {
        // Interface001 ABI order through the camera offset getter.
        virtual unsigned int getBuildNumber() = 0;

        // Getters and setters for INI keys and mod settings (files are not saved automatically)
        virtual double getSettingDouble(const char* name) = 0;
        virtual void setSettingDouble(const char* name, double value) = 0;
        virtual void getSettingString(const char* name, char* buffer, size_t bufferSize) = 0;
        virtual void setSettingString(const char* name, const char* value) = 0;

        // Save changes to disk, or restore all non-numeric (doubles) to their saved values
        virtual void saveSettings() = 0;
        virtual void restoreSettings() = 0;

        // Create gesture mod actions and profiles from SKSE plugins
        typedef void (*GestureCallback)(int pressCount);
        virtual void addGestureAction(GestureCallback callback, const char* mcmMenuName) = 0;
        virtual void beginGestureProfile() = 0;
        virtual void setProfileAction(int gestureNumber, GestureCallback callback) = 0;
        virtual void endGestureProfile() = 0;

        // Fetch VRIK finger position (0=closed to 1=open), and set min/max finger positions
        // VRIK normally controls the range of fingers on its own.  Return control to VRIK with restoreFingers when done.
        // Fingers are indexed as follows: 0=thumb, 1=index, 2=middle, 3=ring, 4=pinky
        virtual float getFingerPos(bool isLeft, int fingerIndex) = 0;
        virtual void setFingerRange(bool isLeft, float min0, float max0, float min1, float max1, float min2, float max2, float min3, float max3, float min4, float max4) = 0;
        virtual void restoreFingers(bool isLeft) = 0;

        //Calculates and gets camera offsetting amount. This is for calling it before VRIK's hook.
        virtual RE::NiPoint3 getCameraOffsettingAmount() = 0;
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

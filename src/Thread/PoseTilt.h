#pragma once
#include <string>
namespace Thread::PoseTilt
{
    void Initialize();
    void OnLoadBoundary(bool ready);
    std::string ResolveGesture(std::string original, float presses);
}

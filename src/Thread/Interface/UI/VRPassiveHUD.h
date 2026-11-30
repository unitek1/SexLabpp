#pragma once

#include "SKSEMenuFramework.h"

namespace Thread::Interface::UI::VRPassiveHUD
{
    // Called from Framework's HUD callback, never from Helper's frame thread.
    // Returns false when Helper/Direct3D is unavailable; callers may hide the
    // passive HUD, but must not reopen a Framework window to display it.
    bool Render(void (*draw)(), bool visible);
}

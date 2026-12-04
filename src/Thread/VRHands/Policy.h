#pragma once
#include <cstdint>
namespace Thread::VRHands::Policy
{
    constexpr std::uint32_t Mask = 0x407f;
    constexpr std::uint32_t Ghost = 0x4000;
    constexpr bool Suppress(bool scene, bool enabled, bool validInput, bool buttonDown, bool holding)
    {
        return scene && enabled && validInput && !buttonDown && !holding;
    }
    constexpr bool Button(int mode, bool grip, bool trigger)
    {
        return mode == 0 ? grip : mode == 1 ? trigger : mode == 2 && (grip || trigger);
    }
    constexpr std::uint32_t Disable(std::uint32_t value) { return (value & ~Mask) | Ghost; }
    constexpr std::uint32_t Restore(std::uint32_t current, std::uint32_t before)
    {
        return (current & Mask) == Ghost ? (current & ~Mask) | (before & Mask) : current;
    }
}

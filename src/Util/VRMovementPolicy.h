#pragma once
namespace VRMovementPolicy
{
    constexpr bool FreezeActorController(bool vr, bool player) { return !(vr && player); }
}

#pragma once
namespace sceneoptions
{
    constexpr int HandTracking(int value) { return value >= -1 && value <= 2 ? value : -1; }
    constexpr bool Switch(int value) { return value == 0 ? false : true; }
}

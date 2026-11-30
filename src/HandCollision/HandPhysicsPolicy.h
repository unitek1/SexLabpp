#pragma once
#include <cstdint>
namespace bridge
{
    // Layer zero + no-collision: also prevents PLANCK's forced HIGGS-vs-controller
    // collision branch, which can bypass the normal no-collision bit.
    constexpr std::uint32_t handFilterMask = 0x407f;
    constexpr std::uint32_t suppressHandFilter(std::uint32_t filter) { return (filter & ~handFilterMask) | 0x4000; }
    constexpr std::uint32_t restoreHandFilter(std::uint32_t current, std::uint32_t before)
    {
        // HIGGS recalculates bit14 each frame; only restore if our layer still exists.
        return (current & 0x7f) == 0 ? (current & ~handFilterMask) | (before & handFilterMask) : current;
    }
    struct DisableLease
    {
        bool owned = false;
        template <class Read, class Disable>
        void acquire(Read read, Disable disable)
        {
            owned = !read();
            if (owned)
                disable();
        }
        template <class Read, class Disable>
        void enforce(Read read, Disable disable)
        {
            if (!read())
                disable();
        }
        template <class Read, class Enable>
        void release(Read read, Enable enable)
        {
            if (owned && read())
                enable();
            owned = false;
        }
    };
}

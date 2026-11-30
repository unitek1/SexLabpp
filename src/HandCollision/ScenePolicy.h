#pragma once
namespace handpatch
{
    // Rank 0 is the unlocking phase, despite continued faction membership.
    constexpr bool PlayerSceneActive(bool loaded, bool livingPlayer, int rank)
    {
        return loaded && livingPlayer && (rank == 1 || rank == 2);
    }
    constexpr bool ShouldSuppress(bool loaded, bool livingPlayer, int rank)
    {
        return PlayerSceneActive(loaded, livingPlayer, rank);
    }
}

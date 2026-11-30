#pragma once
namespace ScenePlanck
{
    void Acquire();
    void Tick();
    void Add(RE::Actor* actor, std::uint64_t owner);
    void RemoveOwner(std::uint64_t owner);
    void Clear(const char* reason);
    void OnLoadBoundary(bool ready);
    inline std::uint64_t CollisionOwner(RE::FormID actor) { return (1ull << 32) | actor; }
}

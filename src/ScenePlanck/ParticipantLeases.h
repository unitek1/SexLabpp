#pragma once
#include <cstdint>
#include <set>
#include <unordered_map>
#include <utility>
namespace sceneplanck
{
    // P+ preparation and collision locks can overlap, including animation changes.
    // Release the external ignore only after the last of our owners finishes.
    template <class Reference>
    class ParticipantLeases
    {
        struct Entry
        {
            Reference actor;
            std::set<std::uint64_t> owners;
        };
        std::unordered_map<std::uint32_t, Entry> entries;

      public:
        template <class First>
        void Add(std::uint32_t id, Reference actor, std::uint64_t owner, First first)
        {
            auto [it, inserted] = entries.try_emplace(id, Entry{ std::move(actor), {} });
            it->second.owners.insert(owner);
            if (inserted)
                first(it->second.actor);
        }
        template <class Last>
        void RemoveOwner(std::uint64_t owner, Last last)
        {
            for (auto it = entries.begin(); it != entries.end();) {
                if (it->second.owners.erase(owner) > 0 && it->second.owners.empty()) {
                    last(it->second.actor);
                    it = entries.erase(it);
                } else
                    ++it;
            }
        }
        template <class Last>
        void Clear(Last last)
        {
            for (auto& [id, entry] : entries) {
                (void)id;
                last(entry.actor);
            }
            entries.clear();
        }
        template <class F>
        void ForEach(F action)
        {
            for (auto& [id, entry] : entries) {
                (void)id;
                action(entry.actor);
            }
        }
        std::size_t Size() const { return entries.size(); }
    };
}

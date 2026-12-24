#pragma once

#include "SavedGame.hpp"

#include <cstdint>
#include <filesystem>
#include <string>
#include <vector>

namespace Game {
struct WorldEntry {
    std::filesystem::path folder;
    WorldRules rules;
    std::uint32_t seed = 0;
    std::int64_t lastPlayed = 0;
    double playSeconds = 0.0;
    int day = 1;
    bool playable = true;
};

class WorldLibrary {
   public:
    explicit WorldLibrary(std::filesystem::path root) : root(std::move(root)) {}

    std::vector<WorldEntry> list() const;
    std::filesystem::path create(WorldRules rules) const;
    bool rename(const WorldEntry& entry, const std::string& name) const;
    bool remove(const WorldEntry& entry) const;
    void adoptLegacyFile(const std::filesystem::path& file) const;
    const std::filesystem::path& folder() const noexcept { return root; }

   private:
    std::filesystem::path root;
};
}

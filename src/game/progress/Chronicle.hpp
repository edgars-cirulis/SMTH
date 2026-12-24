#pragma once

#include "engine/voxel/VoxelTypes.hpp"

#include <cstdint>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Game {
struct Deed {
    int day = 1;
    std::string text;
};

struct FoundStone {
    Engine::Voxel::Int3 heart{};
    std::string name;
};

struct FoundRegion {
    std::uint32_t id = 0;
    std::string name;
};

struct LorePage {
    std::string_view title;
    std::string_view text;
};

std::span<const LorePage> lorePages() noexcept;

class Chronicle {
   public:
    static constexpr std::size_t kMostDeeds = 200;

    void record(int day, std::string text);
    bool discover(std::uint32_t id, const std::string& name);
    bool attune(Engine::Voxel::Int3 heart, const std::string& name);
    bool attuned(Engine::Voxel::Int3 heart) const;
    const LorePage* readNext();

    const std::vector<Deed>& deeds() const noexcept { return history; }
    const std::vector<FoundStone>& stones() const noexcept { return waystones; }
    const std::vector<FoundRegion>& regions() const noexcept { return lands; }
    std::size_t pagesRead() const noexcept { return pages; }

    int riftsClosed = 0;
    float riftClock = 0.0f;
    bool cryptSeen = false;

    std::string save() const;
    void load(std::string_view text);

   private:
    std::vector<Deed> history;
    std::vector<FoundStone> waystones;
    std::vector<FoundRegion> lands;
    std::size_t pages = 0;
};
}

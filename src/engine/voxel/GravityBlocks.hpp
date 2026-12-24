#pragma once

#include "ChunkManager.hpp"

#include <cstddef>
#include <functional>
#include <vector>

namespace Engine::Voxel {
class GravityBlocks {
   public:
    static constexpr std::size_t kMovesPerStep = 64;

    void notify(Int3 position);

    std::size_t step(ChunkManager& world, const std::function<bool(Int3)>& blocked = {});

    bool idle() const noexcept { return pending.empty(); }
    const std::vector<BlockChange>& landed() const noexcept { return landings; }

   private:
    struct Entry {
        Int3 cell;
        bool falling = false;
    };

    std::vector<Entry> pending;
    std::vector<BlockChange> landings;
};
}

#pragma once

#include "ChunkManager.hpp"

#include <cstddef>
#include <functional>
#include <vector>

namespace Engine::Voxel {

// Sand, red sand and gravel fall. After a block changed, the block itself and the one above it are
// checked on the next step; one that has only air or water under it moves a block down, and is checked
// again on the step after, until it rests. The blocks are changed with ChunkManager::setBlock, so the
// moves are saved like any other edit.
class GravityBlocks {
   public:
    // Blocks moved by one step. A pile that loses its floor takes several steps to come down; the rest
    // waits for the next one.
    static constexpr std::size_t kMovesPerStep = 64;

    // The block at this position changed: it may need support, and the block above it may have lost its own.
    void notify(Int3 position);

    // One game tick. blocked says which cells a falling block must not enter right now, such as the one the
    // player stands in; the block waits above it. Returns how many blocks moved.
    std::size_t step(ChunkManager& world, const std::function<bool(Int3)>& blocked = {});

    // Nothing is waiting to be checked.
    bool idle() const noexcept { return pending.empty(); }

   private:
    std::vector<Int3> pending;
};

}  // namespace Engine::Voxel

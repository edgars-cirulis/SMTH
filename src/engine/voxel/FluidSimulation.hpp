#pragma once

#include "ChunkManager.hpp"

#include <cstddef>
#include <deque>
#include <unordered_set>
#include <vector>

namespace Engine::Voxel {

// Flowing water, with the rules of the game. A source (Blocks::Water) never runs out. Water spreads from it
// to the sides, one block less at a time, until nothing is left after seven blocks; it falls where there is
// nothing under it, and falling water spreads again when it lands. Where there is a drop within four blocks
// the water runs towards it instead of in every direction. Water with nothing feeding it dries up, one level
// at a time, and two sources beside a block of water on a floor make it a source (so a pool fills up and
// stays full).
//
// A block is looked at when it, or one beside it, has changed (notify). The water moves every fifth tick,
// four times a second like the game's, and at most kCellsPerFlow blocks are looked at each time, so that
// a flood is spread over several moves instead of one long hitch. All changes go through
// ChunkManager::setBlock, so they are saved like an edit. Columns that are not loaded are walls.
class FluidSimulation {
   public:
    static constexpr int kTicksPerFlow = 5;
    static constexpr std::size_t kCellsPerFlow = 512;
    // How far from a block the water looks for a place to fall to.
    static constexpr int kSlopeDistance = 4;
    // Water whose surroundings are not loaded yet is looked at again after this many moves (two seconds).
    static constexpr int kRetryMoves = 8;

    // The block at this position changed: it and the six blocks around it are looked at on the next move.
    void notify(Int3 position);

    // One game tick. Does something only every kTicksPerFlow-th call. Returns how many blocks changed.
    std::size_t step(ChunkManager& world);

    // Nothing is waiting to be looked at. Water at the edge of the loaded world, whose surroundings are not
    // all there yet, is not counted: it is looked at again from time to time (see deferred).
    bool idle() const noexcept { return queue.empty(); }
    std::size_t pending() const noexcept { return queue.size(); }
    // How many blocks are waiting for the columns around them to be loaded.
    std::size_t deferred() const noexcept { return waiting.size(); }

   private:
    void enqueue(Int3 position);
    void look(ChunkManager& world, Int3 position, std::size_t& changed);

    std::deque<Int3> queue;
    std::unordered_set<Int3, Int3Hash> queued;
    // Water that could not be looked at, because a column around it was not loaded: what it would find there
    // is made up, so it waits.
    std::vector<Int3> waiting;
    std::unordered_set<Int3, Int3Hash> isWaiting;
    int ticksSinceFlow = 0;
    int ticksSinceRetry = 0;
};

}  // namespace Engine::Voxel

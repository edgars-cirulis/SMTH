#pragma once

#include "ChunkManager.hpp"

#include <cstddef>
#include <deque>
#include <unordered_set>
#include <vector>

namespace Engine::Voxel {
class FluidSimulation {
   public:
    static constexpr int kTicksPerFlow = 5;
    static constexpr std::size_t kCellsPerFlow = 512;
    static constexpr int kSlopeDistance = 4;
    static constexpr int kRetryMoves = 8;

    void notify(Int3 position);

    std::size_t step(ChunkManager& world);

    bool idle() const noexcept { return queue.empty(); }
    std::size_t pending() const noexcept { return queue.size(); }
    std::size_t deferred() const noexcept { return waiting.size(); }

   private:
    void enqueue(Int3 position);
    void look(ChunkManager& world, Int3 position, std::size_t& changed);

    std::deque<Int3> queue;
    std::unordered_set<Int3, Int3Hash> queued;
    std::vector<Int3> waiting;
    std::unordered_set<Int3, Int3Hash> isWaiting;
    int ticksSinceFlow = 0;
    int ticksSinceRetry = 0;
};
}

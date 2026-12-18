#include "GravityBlocks.hpp"

#include "Blocks.hpp"

#include <utility>

namespace Engine::Voxel {

void GravityBlocks::notify(Int3 position)
{
    pending.push_back(position);
    pending.push_back({ position.x, position.y + 1, position.z });
}

std::size_t GravityBlocks::step(ChunkManager& world, const std::function<bool(Int3)>& blocked)
{
    std::vector<Int3> queue;
    queue.swap(pending);

    std::size_t moved = 0;
    for (std::size_t i = 0; i < queue.size(); ++i) {
        if (moved >= kMovesPerStep) {
            pending.insert(pending.end(), queue.begin() + static_cast<std::ptrdiff_t>(i), queue.end());
            break;
        }
        const Int3 at = queue[i];
        const BlockId id = world.getBlock(at.x, at.y, at.z);
        if (!blockDefinition(id).affectedByGravity)
            continue;

        const Int3 below{ at.x, at.y - 1, at.z };
        if (below.y < WorldMinY)
            continue;
        const BlockId under = world.getBlock(below.x, below.y, below.z);
        if (under != Air && under != Blocks::Water)
            continue;  // It rests.
        if (blocked && blocked(below)) {
            pending.push_back(at);
            continue;
        }
        // Not loaded, or outside the world: the block stays where it is. The light of all the moves of the step
        // is worked out together at the end.
        if (!world.setBlock(below.x, below.y, below.z, id, ChunkManager::LightUpdate::Later))
            continue;
        world.setBlock(at.x, at.y, at.z, Air, ChunkManager::LightUpdate::Later);
        ++moved;
        pending.push_back(below);                     // Still falling, or landing on something.
        pending.push_back({ at.x, at.y + 1, at.z });  // What stood on it has lost its support.
    }
    world.updateLight();
    return moved;
}

}  // namespace Engine::Voxel

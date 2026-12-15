#pragma once

#include "DungeonBuilder.hpp"
#include "WorldGenerator.hpp"

#include <cstdint>

namespace Engine::Voxel {

struct StarterWorldStats {
    WorldGenerationStats overworld{};
    DungeonBuildResult crypt{};
    std::size_t chunks = 0;
    std::size_t blocks = 0;
    int cryptFloorY = 0;
};

// Builds the deterministic hybrid starter world: a procedural overworld and
// one handcrafted crypt placed on a raised platform.
class StarterWorldBuilder {
   public:
    static StarterWorldStats build(VoxelWorld& world, const BlockRegistry& blocks, std::uint32_t seed = 0xC05F05u);
};

}  // namespace Engine::Voxel

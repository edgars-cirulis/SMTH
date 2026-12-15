#pragma once

#include "BlockRegistry.hpp"
#include "VoxelWorld.hpp"

#include <string>
#include <vector>

namespace Engine::Voxel {

struct DungeonBlueprint {
    std::string name;
    std::vector<std::string> layout;
    int wallHeight = 5;
    BlockId floorBlock = BlockRegistry::Brick;
    BlockId wallBlock = BlockRegistry::Stone;
    BlockId accentBlock = BlockRegistry::Moss;
};

struct DungeonBuildResult {
    Int3 origin{};
    Int3 size{};
    std::size_t blocksPlaced = 0;
};

class DungeonBuilder {
   public:
    static DungeonBlueprint makeCryptBlueprint();
    static DungeonBuildResult build(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin);
};

}  // namespace Engine::Voxel

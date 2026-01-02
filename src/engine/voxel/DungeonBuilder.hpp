#pragma once

#include "Blocks.hpp"
#include "VoxelWorld.hpp"

#include <string_view>
#include <vector>

namespace Engine::Voxel {
struct DungeonBlueprint {
    std::vector<std::string_view> layout;
    int wallHeight = 5;
    BlockId floorBlock = Blocks::Brick;
    BlockId wallBlock = Blocks::Stone;
    BlockId accentBlock = Blocks::Moss;

    int width() const;
    int depth() const { return static_cast<int>(layout.size()); }
};

DungeonBlueprint makeCryptBlueprint();

std::size_t buildDungeon(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin);
}

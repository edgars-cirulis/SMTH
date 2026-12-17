#pragma once

#include "Blocks.hpp"
#include "VoxelWorld.hpp"

#include <string_view>
#include <vector>

namespace Engine::Voxel {

// A floor plan: '#' is a wall, 'D' a doorway, '.' open floor, ' ' nothing.
struct DungeonBlueprint {
    std::vector<std::string_view> layout;
    int wallHeight = 5;
    BlockId floorBlock = Blocks::Brick;
    BlockId wallBlock = Blocks::Stone;
    BlockId accentBlock = Blocks::Moss;  // Scattered along the tops of walls.

    int width() const;
    int depth() const { return static_cast<int>(layout.size()); }
};

DungeonBlueprint makeCryptBlueprint();

// Places the blueprint with its floor at origin.y. Returns the number of blocks placed.
std::size_t buildDungeon(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin);

}  // namespace Engine::Voxel

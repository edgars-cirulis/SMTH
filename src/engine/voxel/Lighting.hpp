#pragma once

#include "VoxelWorld.hpp"

#include <vector>

namespace Engine::Voxel {

// Minecraft-style light. Every block has a sky light and a block light, 0 to 15.
//
// Sky light is 15 in every column down to the first block that filters light.
// Straight down through air it stays 15; through leaves and water it loses one
// per block. From there it spreads to the six neighbours, one level less each
// step, so a cave mouth fades into the dark and a roof stays dark at noon.
//
// Block light starts at the emission of a block and spreads the same way.
//
// Opaque blocks hold no light. The values live in the sections (VoxelChunk) and
// reach the mesher through the snapshot. All functions return the sections whose
// light changed; those and everything that reads their border are marked dirty.
class Lighting {
   public:
    // Every loaded section, from scratch.
    static std::vector<Int3> lightAll(VoxelWorld& world);

    // A chunk column that has just been generated or restored. Its light is
    // computed and flows into the loaded columns around it.
    static std::vector<Int3> lightColumn(VoxelWorld& world, int columnX, int columnZ);

    // After the block at (x, y, z) changed.
    static std::vector<Int3> updateAfterEdit(VoxelWorld& world, int x, int y, int z);

    // After blocks changed anywhere in the rectangle of columns from (minX, minZ) to (maxX, maxZ), both
    // inclusive, in block coordinates. One pass lights the whole rectangle, which is far cheaper than a pass
    // for each of many edits that lie close together.
    static std::vector<Int3> updateAfterEdits(VoxelWorld& world, int minX, int minZ, int maxX, int maxZ);
};

}  // namespace Engine::Voxel

#pragma once

#include "VoxelWorld.hpp"

#include <vector>

namespace Engine::Voxel {
class Lighting {
   public:
    static std::vector<Int3> lightAll(VoxelWorld& world);

    static std::vector<Int3> lightColumn(VoxelWorld& world, int columnX, int columnZ);

    static std::vector<Int3> updateAfterEdit(VoxelWorld& world, int x, int y, int z);

    static std::vector<Int3> updateAfterEdits(VoxelWorld& world, int minX, int minZ, int maxX, int maxZ);
};
}

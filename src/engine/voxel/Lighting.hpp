#pragma once

#include "VoxelWorld.hpp"

#include <functional>
#include <vector>

namespace Engine::Voxel {
class Lighting {
   public:
    using ColumnFilter = std::function<bool(int, int)>;

    static std::vector<Int3> lightAll(VoxelWorld& world);

    static std::vector<Int3> lightColumn(VoxelWorld& world, int columnX, int columnZ, const ColumnFilter& ignored = {});

    static std::vector<Int3> updateAfterEdit(VoxelWorld& world, int x, int y, int z, const ColumnFilter& ignored = {});

    static std::vector<Int3> updateAfterEdits(VoxelWorld& world, int minX, int minZ, int maxX, int maxZ, const ColumnFilter& ignored = {});
};
}

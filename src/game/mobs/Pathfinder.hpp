#pragma once

#include "engine/voxel/VoxelWorld.hpp"

#include <vector>

namespace Game {
struct PathNeeds {
    int height = 2;
    int drop = 3;
    int range = 20;
    int effort = 900;
};

std::vector<Engine::Voxel::Int3> findPath(Engine::Voxel::Int3 from,
                                          Engine::Voxel::Int3 to,
                                          const PathNeeds& needs,
                                          Engine::Voxel::BlockView& blocks);
bool standable(Engine::Voxel::Int3 cell, int height, Engine::Voxel::BlockView& blocks);
}

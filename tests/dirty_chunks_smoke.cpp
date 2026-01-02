#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/VoxelWorld.hpp"

#include <algorithm>
#include <cassert>
#include <iostream>
#include <random>
#include <set>
#include <tuple>

using namespace Engine::Voxel;

namespace {
std::set<std::tuple<int, int, int>> dirtyByScanning(const VoxelWorld& world)
{
    std::set<std::tuple<int, int, int>> result;
    for (const auto& [coord, chunk] : world.allChunks())
        if (chunk.dirtyMesh())
            result.insert({ coord.x, coord.y, coord.z });
    return result;
}

std::set<std::tuple<int, int, int>> dirtyByCandidates(VoxelWorld& world)
{
    std::set<std::tuple<int, int, int>> result;
    world.forEachDirtyChunk([&](Int3 coord, const VoxelChunk& chunk) {
        assert(chunk.dirtyMesh());
        result.insert({ coord.x, coord.y, coord.z });
    });
    return result;
}

void testCandidatesMatchTheFlags()
{
    VoxelWorld world;
    std::mt19937 random(5);
    for (int step = 0; step < 4000; ++step) {
        const int x = int(random() % 96) - 48;
        const int y = int(random() % 96) - 16;
        const int z = int(random() % 96) - 48;
        const Int3 coord{ int(random() % 7) - 3, int(random() % 4), int(random() % 7) - 3 };
        switch (random() % 8) {
            case 0:
            case 1:
            case 2:
                world.setBlock(x, y, z, random() % 3 == 0 ? Air : Blocks::Stone);
                break;
            case 3:
                world.ensureChunk(coord);
                break;
            case 4:
                world.insertChunk(coord, VoxelChunk{});
                break;
            case 5:
                if (std::optional<VoxelChunk> extracted = world.extractChunk(coord))
                    assert(extracted->dirtyMesh() || !extracted->dirtyMesh());
                break;
            case 6:
                if (VoxelChunk* chunk = world.findChunk(coord)) {
                    (void)chunk;
                    world.markChunkMeshClean(coord, world.meshRevisionToken(coord));
                }
                break;
            default:
                world.markLightChanged(coord);
                break;
        }
        if (step % 50 == 0)
            assert(dirtyByCandidates(world) == dirtyByScanning(world));
    }
    assert(dirtyByCandidates(world) == dirtyByScanning(world));

    for (const Int3 coord : world.chunkCoordinates())
        world.markChunkMeshClean(coord, world.meshRevisionToken(coord));
    assert(dirtyByCandidates(world).empty() && dirtyByScanning(world).empty());
    world.setBlock(0, 0, 0, Blocks::Stone);
    assert(dirtyByCandidates(world) == dirtyByScanning(world) && !dirtyByScanning(world).empty());
    world.clear();
    assert(dirtyByCandidates(world).empty());
}

void testNearestColumnsAreMeshedFirst()
{
    ChunkManager manager(2);
    manager.initializeStarterWorld();
    manager.loadAround({ 2, 4, -1 }, 3);
    std::vector<Int3> order;
    for (int i = 0; i < 60; ++i) {
        assert(manager.scheduleDirtyMeshes(1) == 1);
        manager.waitForMeshingIdle();
        for (ChunkMeshBuildResult& result : manager.takeCompletedMeshResults()) {
            order.push_back(result.coordinate);
            manager.markMeshUploaded(result);
        }
    }
    assert(order.size() == 60);
    int previous = -1;
    for (const Int3 coord : order) {
        const int distance = (coord.x - 2) * (coord.x - 2) + (coord.z + 1) * (coord.z + 1);
        assert(distance >= previous);
        previous = distance;
    }
    assert(order.front().x == 2 && order.front().z == -1);
    for (const Int3 coord : order)
        if (coord.x == 2 && coord.z == -1)
            assert(coord.y <= order.front().y);
}
}

int main()
{
    testCandidatesMatchTheFlags();
    testNearestColumnsAreMeshedFirst();
    std::cout << "dirty_chunks_smoke ok\n";
    return 0;
}

// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/Raycast.hpp"
#include "engine/voxel/WorldSave.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>

using namespace Engine::Voxel;

namespace {

void testRaycast()
{
    const auto only = [](Int3 block) { return [block](int x, int y, int z) { return Int3{ x, y, z } == block; }; };

    const auto ahead = raycast({ 0.5, 0.5, 0.5 }, { 1.0, 0.0, 0.0 }, 6.0, only({ 4, 0, 0 }));
    assert(ahead && ahead->block == (Int3{ 4, 0, 0 }) && ahead->normal == (Int3{ -1, 0, 0 }));

    // Straight down onto the top face, through negative coordinates.
    const auto down = raycast({ -0.5, 2.5, -0.5 }, { 0.0, -1.0, 0.0 }, 6.0, only({ -1, -1, -1 }));
    assert(down && down->block == (Int3{ -1, -1, -1 }) && down->normal == (Int3{ 0, 1, 0 }));

    // Out of reach, and pointing the other way.
    assert(!raycast({ 0.5, 0.5, 0.5 }, { 1.0, 0.0, 0.0 }, 3.0, only({ 4, 0, 0 })));
    assert(!raycast({ 0.5, 0.5, 0.5 }, { -1.0, 0.0, 0.0 }, 60.0, only({ 4, 0, 0 })));

    // A diagonal ray still enters through a single face.
    const double d = 1.0 / std::sqrt(2.0);
    const auto diagonal = raycast({ 0.5, 0.2, 0.5 }, { d, d, 0.0 }, 6.0, only({ 2, 1, 0 }));
    assert(diagonal && std::abs(diagonal->normal.x) + std::abs(diagonal->normal.y) + std::abs(diagonal->normal.z) == 1);

    const auto inside = raycast({ 0.5, 0.5, 0.5 }, { 0.0, 0.0, 1.0 }, 6.0, only({ 0, 0, 0 }));
    assert(inside && inside->normal == Int3{});
}

// A block in the corner of one chunk darkens corners in the diagonal chunk.
void testDiagonalNeighbour()
{
    VoxelWorld world;
    world.setBlock(16, 0, 16, Blocks::Stone);  // First block of chunk (1, 0, 1).
    const Int3 diagonal{ 1, 0, 1 };
    const auto darkest = [&] {
        float value = 1.0f;
        for (const VoxelVertex& vertex : GreedyMesher::build(world, diagonal).vertices)
            value = std::min(value, vertex.ambientOcclusion);
        return value;
    };
    assert(darkest() == 1.0f);
    const std::uint64_t before = world.meshRevisionToken(diagonal);
    assert(world.markChunkMeshClean(diagonal, before));

    // Diagonally above that block, in chunk (0, 0, 0).
    world.setBlock(15, 1, 15, Blocks::Stone);
    assert(world.findChunk(diagonal)->dirtyMesh());
    assert(world.meshRevisionToken(diagonal) != before);
    assert(darkest() < 1.0f);
}

// An edit must not wait behind the chunks that are still loading.
void testEditedChunksJumpTheQueue()
{
    ChunkManager manager(1);
    manager.initializeStarterWorld();                    // Every chunk is waiting to be meshed.
    assert(manager.setBlock(8, 200, 8, Blocks::Brick));  // Last in the usual order.
    manager.scheduleDirtyMeshes(1);
    manager.waitForMeshingIdle();
    const auto results = manager.takeCompletedMeshResults();
    assert(std::any_of(results.begin(), results.end(),
                       [](const ChunkMeshBuildResult& result) { return result.coordinate == Int3{ 0, 12, 0 }; }));
}

void moveAwayAndBack(ChunkManager& manager)
{
    manager.updateStreaming({ 20, 0, 20 }, 2, 64);
    manager.updateStreaming({ 0, 0, 0 }, 2, 64);
}

void testPersistence(const std::filesystem::path& file)
{
    std::filesystem::remove(file);
    assert(!loadWorld(file, kDefaultWorldSeed));

    int groundY = WorldMaxY;
    {
        ChunkManager manager(1);
        manager.initializeStarterWorld();
        assert(manager.edits().size() == 0 && manager.editCount() == 0);

        while (manager.getBlock(8, groundY, 8) == Air)
            --groundY;
        assert(manager.setBlock(8, groundY, 8, Air));         // Dig.
        assert(manager.setBlock(8, 200, 8, Blocks::Brick));   // Build above the terrain.
        assert(!manager.setBlock(8, 200, 8, Blocks::Brick));  // No change, no edit.
        assert(manager.edits().size() == 2 && manager.editCount() == 2);

        // A column outside the starter area.
        manager.updateStreaming({ 10, 0, 0 }, 1, 64);
        assert(manager.setBlock(165, 120, 5, Blocks::Sand));

        // Unloading and returning keeps the edits.
        moveAwayAndBack(manager);
        assert(manager.getBlock(8, groundY, 8) == Air);
        assert(manager.getBlock(8, 200, 8) == Blocks::Brick);

        saveWorld(file, kDefaultWorldSeed, manager.edits());
        saveWorld(file, kDefaultWorldSeed, manager.edits());  // Replaces the file.
    }

    ChunkManager manager(1);
    auto saved = loadWorld(file, kDefaultWorldSeed);
    assert(saved && saved->size() == 3);
    manager.initializeStarterWorld(kDefaultWorldSeed, std::move(*saved));
    assert(manager.getBlock(8, groundY, 8) == Air);
    assert(manager.getBlock(8, 200, 8) == Blocks::Brick);
    assert(manager.getBlock(165, 120, 5) == Air);  // Not generated yet.
    manager.updateStreaming({ 10, 0, 0 }, 1, 64);
    assert(manager.getBlock(165, 120, 5) == Blocks::Sand);
    assert(manager.edits().size() == 3);  // Still there for the next save.
}

bool refuses(const std::filesystem::path& file, std::uint32_t seed)
{
    try {
        loadWorld(file, seed);
    } catch (const std::exception&) {
        return true;
    }
    return false;
}

void testDamagedSaves(const std::filesystem::path& file)
{
    assert(refuses(file, kDefaultWorldSeed + 1));
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1);
    assert(refuses(file, kDefaultWorldSeed));
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "not a save";
    assert(refuses(file, kDefaultWorldSeed));
    std::filesystem::resize_file(file, 0);
    assert(refuses(file, kDefaultWorldSeed));
}

}  // namespace

int main()
{
    testRaycast();
    testDiagonalNeighbour();
    testEditedChunksJumpTheQueue();
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "csos_block_editing_smoke.sav";
    testPersistence(file);
    testDamagedSaves(file);
    std::filesystem::remove(file);
    std::cout << "Block editing smoke passed\n";
    return 0;
}

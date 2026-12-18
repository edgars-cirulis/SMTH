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
#include <iterator>
#include <string>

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
    const StarterWorldStats stats = manager.initializeStarterWorld();  // Every chunk is waiting to be meshed.
    const int x = floorDiv(stats.spawnX, ChunkSize) * ChunkSize + 8;
    const int z = floorDiv(stats.spawnZ, ChunkSize) * ChunkSize + 8;
    assert(manager.setBlock(x, 200, z, Blocks::Brick));  // Last in the usual order.
    manager.scheduleDirtyMeshes(1);
    manager.waitForMeshingIdle();
    const auto results = manager.takeCompletedMeshResults();
    const Int3 edited{ floorDiv(x, ChunkSize), 12, floorDiv(z, ChunkSize) };
    assert(std::any_of(results.begin(), results.end(), [&](const ChunkMeshBuildResult& result) { return result.coordinate == edited; }));
}

void moveAwayAndBack(ChunkManager& manager, Int3 home)
{
    manager.loadAround({ home.x + 20, 0, home.z + 20 }, 2);
    manager.loadAround(home, 2);
}

void testPersistence(const std::filesystem::path& file)
{
    std::filesystem::remove(file);
    assert(!loadWorld(file, kDefaultWorldSeed));

    int groundY = WorldMaxY;
    int originX = 0;  // A block in the middle of the column the player starts in.
    int originZ = 0;
    {
        ChunkManager manager(1);
        const StarterWorldStats stats = manager.initializeStarterWorld();
        assert(manager.edits().size() == 0 && manager.editCount() == 0);
        originX = floorDiv(stats.spawnX, ChunkSize) * ChunkSize;
        originZ = floorDiv(stats.spawnZ, ChunkSize) * ChunkSize;
        const int x = originX + 8;
        const int z = originZ + 8;

        while (groundY > WorldMinY && manager.getBlock(x, groundY, z) == Air)
            --groundY;
        assert(groundY > WorldMinY);
        assert(manager.setBlock(x, groundY, z, Air));         // Dig.
        assert(manager.setBlock(x, 200, z, Blocks::Brick));   // Build above the terrain.
        assert(!manager.setBlock(x, 200, z, Blocks::Brick));  // No change, no edit.
        assert(manager.edits().size() == 2 && manager.editCount() == 2);

        // A column outside the starter area.
        const Int3 away{ floorDiv(originX, ChunkSize) + 10, 0, floorDiv(originZ, ChunkSize) };
        manager.loadAround(away, 1);
        assert(manager.setBlock(originX + 165, 120, originZ + 5, Blocks::Sand));

        // Unloading and returning keeps the edits.
        moveAwayAndBack(manager, { floorDiv(originX, ChunkSize), 0, floorDiv(originZ, ChunkSize) });
        assert(manager.getBlock(x, groundY, z) == Air);
        assert(manager.getBlock(x, 200, z) == Blocks::Brick);

        saveWorld(file, kDefaultWorldSeed, manager.edits());
        saveWorld(file, kDefaultWorldSeed, manager.edits());  // Replaces the file.
    }

    ChunkManager manager(1);
    auto saved = loadWorld(file, kDefaultWorldSeed);
    assert(saved && saved->size() == 3);
    manager.initializeStarterWorld(kDefaultWorldSeed, std::move(*saved));
    assert(manager.getBlock(originX + 8, groundY, originZ + 8) == Air);
    assert(manager.getBlock(originX + 8, 200, originZ + 8) == Blocks::Brick);
    assert(manager.getBlock(originX + 165, 120, originZ + 5) == Air);  // Not generated yet.
    manager.loadAround({ floorDiv(originX, ChunkSize) + 10, 0, floorDiv(originZ, ChunkSize) }, 1);
    assert(manager.getBlock(originX + 165, 120, originZ + 5) == Blocks::Sand);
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

// A save from an older generator is told apart from a damaged one, so that the game can keep it.
void testOutdatedSave(const std::filesystem::path& file)
{
    std::string data = "CSOSWRLD";
    const auto put = [&](std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            data.push_back(static_cast<char>((value >> (8 * i)) & 0xffu));
    };
    put(1);  // The first generator.
    put(kDefaultWorldSeed);
    put(0);
    std::ofstream(file, std::ios::binary | std::ios::trunc) << data;
    bool outdated = false;
    try {
        loadWorld(file, kDefaultWorldSeed);
    } catch (const OutdatedWorldSave&) {
        outdated = true;
    }
    assert(outdated);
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

// What the game's autosave does: encode under the world's lock, write from another thread later.
void testEncodeThenWrite(const std::filesystem::path& file)
{
    ChunkManager manager(1);
    manager.initializeStarterWorld(kDefaultWorldSeed);
    manager.loadAround({ 0, 0, 0 }, 1);
    assert(manager.setBlock(3, 100, 3, Blocks::Brick));
    assert(manager.setBlock(4, 100, 3, Blocks::Glowstone));

    const ChunkManager::EncodedEdits encoded = manager.encodeEdits(kDefaultWorldSeed);
    assert(encoded.editCount == 2 && !encoded.data.empty());
    // Edits made after encoding are not in it, and it does not change.
    assert(manager.setBlock(5, 100, 3, Blocks::Stone));
    assert(manager.editCount() == 3);

    writeWorldFile(file, encoded.data);
    const auto loaded = loadWorld(file, kDefaultWorldSeed);
    assert(loaded && loaded->size() == 2);
    assert(loaded->column(0, 0) && loaded->column(0, 0)->at({ 3, 100, 3 }) == Blocks::Brick);
    assert(loaded->column(0, 0)->at({ 4, 100, 3 }) == Blocks::Glowstone);

    // The file is the same as one that saveWorld writes for the same edits.
    const std::filesystem::path other = file.string() + ".other";
    WorldEdits edits;
    edits.set({ 3, 100, 3 }, Blocks::Brick);
    edits.set({ 4, 100, 3 }, Blocks::Glowstone);
    saveWorld(other, kDefaultWorldSeed, edits);
    std::ifstream a(file, std::ios::binary), b(other, std::ios::binary);
    const std::string first{ std::istreambuf_iterator<char>(a), {} };
    const std::string second{ std::istreambuf_iterator<char>(b), {} };
    assert(first.size() == encoded.data.size());
    assert(first == encoded.data);
    assert(second.size() == first.size());
    std::filesystem::remove(other);

    // A write that cannot happen throws, and leaves the earlier file alone.
    bool threw = false;
    try {
        writeWorldFile(std::filesystem::temp_directory_path() / "csos_no_such_folder" / "world.sav", encoded.data);
    } catch (const std::exception&) {
        threw = true;
    }
    assert(threw);
    assert(loadWorld(file, kDefaultWorldSeed));
}

// An edit in a column that is not loaded, or outside the world, is refused and leaves nothing behind.
void testRefusedEdits()
{
    ChunkManager manager(1);
    manager.initializeStarterWorld(kDefaultWorldSeed);
    manager.loadAround({ 0, 0, 0 }, 1);
    assert(manager.isColumnLoaded(0, 0));
    assert(!manager.isColumnLoaded(400, 400));
    assert(!manager.setBlock(0, WorldMaxY + 1, 0, Blocks::Stone));
    assert(!manager.setBlock(0, WorldMinY - 1, 0, Blocks::Stone));
    assert(!manager.setBlock(400 * ChunkSize, 70, 400 * ChunkSize, Blocks::Stone));
    assert(manager.editCount() == 0 && manager.edits().size() == 0);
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
    testOutdatedSave(file);
    testEncodeThenWrite(file);
    testRefusedEdits();
    std::filesystem::remove(file);
    std::cout << "Block editing smoke passed\n";
    return 0;
}

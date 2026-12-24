#ifdef NDEBUG
#undef NDEBUG
#endif

#include "TempWorld.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/Raycast.hpp"
#include "engine/voxel/WorldSave.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>
#include <limits>
#include <string>

using namespace Engine::Voxel;

namespace {
void testRaycast()
{
    const auto cast = [](std::array<double, 3> from, std::array<double, 3> way, double reach, Int3 block) {
        return raycastBoxes(from, way, reach, [block](int x, int y, int z) {
            BoxList boxes;
            if (Int3{ x, y, z } == block)
                boxes.add(0, 0, 0, 16, 16, 16);
            return boxes;
        });
    };

    const auto ahead = cast({ 0.5, 0.5, 0.5 }, { 1.0, 0.0, 0.0 }, 6.0, { 4, 0, 0 });
    assert(ahead && ahead->block == (Int3{ 4, 0, 0 }) && ahead->normal == (Int3{ -1, 0, 0 }));

    const auto down = cast({ -0.5, 2.5, -0.5 }, { 0.0, -1.0, 0.0 }, 6.0, { -1, -1, -1 });
    assert(down && down->block == (Int3{ -1, -1, -1 }) && down->normal == (Int3{ 0, 1, 0 }));

    assert(!cast({ 0.5, 0.5, 0.5 }, { 1.0, 0.0, 0.0 }, 3.0, { 4, 0, 0 }));
    assert(!cast({ 0.5, 0.5, 0.5 }, { -1.0, 0.0, 0.0 }, 60.0, { 4, 0, 0 }));

    const double d = 1.0 / std::sqrt(2.0);
    const auto diagonal = cast({ 0.5, 0.2, 0.5 }, { d, d, 0.0 }, 6.0, { 2, 1, 0 });
    assert(diagonal && std::abs(diagonal->normal.x) + std::abs(diagonal->normal.y) + std::abs(diagonal->normal.z) == 1);

    const auto inside = cast({ 0.5, 0.5, 0.5 }, { 0.0, 0.0, 1.0 }, 6.0, { 0, 0, 0 });
    assert(inside && inside->normal == Int3{});
}

void testDiagonalNeighbour()
{
    VoxelWorld world;
    world.setBlock(16, 0, 16, Blocks::Stone);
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

    world.setBlock(15, 1, 15, Blocks::Stone);
    assert(world.findChunk(diagonal)->dirtyMesh());
    assert(world.meshRevisionToken(diagonal) != before);
    assert(darkest() < 1.0f);
}

void testEditedChunksJumpTheQueue()
{
    ChunkManager manager(1);
    const StarterWorldStats stats = manager.initializeStarterWorld();
    const int x = floorDiv(stats.spawnX, ChunkSize) * ChunkSize + 8;
    const int z = floorDiv(stats.spawnZ, ChunkSize) * ChunkSize + 8;
    assert(manager.setBlock(x, 200, z, Blocks::Brick));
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

void discard(const std::filesystem::path& file)
{
    std::error_code ignored;
    std::filesystem::remove(file, ignored);
}

void testPersistence()
{
    const Testing::TempFolder folder("csos_block_editing_world");
    int groundY = WorldMaxY;
    int originX = 0;
    int originZ = 0;
    {
        WorldStorage storage(folder.path());
        ChunkManager manager(1);
        manager.setStorage(&storage);
        const StarterWorldStats stats = manager.initializeStarterWorld();
        const std::size_t starterColumns = manager.unsavedColumns();
        assert(starterColumns > 0 && manager.editCount() == 0);
        assert(manager.saveModifiedColumns() == 0);
        originX = floorDiv(stats.spawnX, ChunkSize) * ChunkSize;
        originZ = floorDiv(stats.spawnZ, ChunkSize) * ChunkSize;
        const int x = originX + 8;
        const int z = originZ + 8;

        while (groundY > WorldMinY && manager.getBlock(x, groundY, z) == Air)
            --groundY;
        assert(groundY > WorldMinY);
        assert(manager.setBlock(x, groundY, z, Air));
        assert(manager.setBlock(x, 200, z, Blocks::Brick));
        assert(!manager.setBlock(x, 200, z, Blocks::Brick));
        assert(manager.unsavedColumns() == 1 && manager.editCount() == 2);

        const Int3 away{ floorDiv(originX, ChunkSize) + 10, 0, floorDiv(originZ, ChunkSize) };
        manager.loadAround(away, 1);
        assert(manager.unsavedColumns() == 0);
        assert(storage.readColumn(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize)));
        assert(manager.setBlock(originX + 165, 120, originZ + 5, Blocks::Sand));
        assert(manager.unsavedColumns() == 1);

        moveAwayAndBack(manager, { floorDiv(originX, ChunkSize), 0, floorDiv(originZ, ChunkSize) });
        assert(manager.unsavedColumns() == 0);
        assert(manager.getBlock(x, groundY, z) == Air);
        assert(manager.getBlock(x, 200, z) == Blocks::Brick);

        assert(manager.saveModifiedColumns() == 0);
        assert(storage.flush());
    }

    WorldStorage storage(folder.path());
    ChunkManager manager(1);
    manager.setStorage(&storage);
    manager.initializeStarterWorld();
    assert(manager.getBlock(originX + 8, groundY, originZ + 8) == Air);
    assert(manager.getBlock(originX + 8, 200, originZ + 8) == Blocks::Brick);
    assert(manager.getBlock(originX + 165, 120, originZ + 5) == Air);
    manager.loadAround({ floorDiv(originX, ChunkSize) + 10, 0, floorDiv(originZ, ChunkSize) }, 1);
    assert(manager.getBlock(originX + 165, 120, originZ + 5) == Blocks::Sand);
    assert(manager.unsavedColumns() == 0 && manager.editCount() == 0);
}

void makeLegacySave(const std::filesystem::path& file)
{
    WorldEdits edits;
    edits.set({ 3, 100, 3 }, Blocks::Brick);
    edits.set({ 4, 100, 3 }, Blocks::Glowstone);
    edits.set({ 400, 90, -33 }, Blocks::Sand);
    saveWorld(file, kDefaultWorldSeed, edits);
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

void testOutdatedSave(const std::filesystem::path& file)
{
    std::string data = "CSOSWRLD";
    const auto put = [&](std::uint32_t value) {
        for (int i = 0; i < 4; ++i)
            data.push_back(static_cast<char>((value >> (8 * i)) & 0xffu));
    };
    put(1);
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
    makeLegacySave(file);
    assert(refuses(file, kDefaultWorldSeed + 1));
    std::filesystem::resize_file(file, std::filesystem::file_size(file) - 1);
    assert(refuses(file, kDefaultWorldSeed));
    std::ofstream(file, std::ios::binary | std::ios::trunc) << "not a save";
    assert(refuses(file, kDefaultWorldSeed));
    std::filesystem::resize_file(file, 0);
    assert(refuses(file, kDefaultWorldSeed));
}

std::string readAll(const std::filesystem::path& file)
{
    std::ifstream in(file, std::ios::binary);
    return std::string{ std::istreambuf_iterator<char>(in), {} };
}

void testEncodeThenWrite(const std::filesystem::path& file)
{
    WorldEdits edits;
    edits.set({ 3, 100, 3 }, Blocks::Brick);
    edits.set({ 4, 100, 3 }, Blocks::Glowstone);
    const std::string data = encodeWorld(kDefaultWorldSeed, edits);
    assert(!data.empty());

    writeWorldFile(file, data);
    const auto loaded = loadWorld(file, kDefaultWorldSeed);
    assert(loaded && loaded->size() == 2);
    assert(loaded->column(0, 0) && loaded->column(0, 0)->at({ 3, 100, 3 }) == Blocks::Brick);
    assert(loaded->column(0, 0)->at({ 4, 100, 3 }) == Blocks::Glowstone);

    const std::filesystem::path other = file.string() + ".other";
    saveWorld(other, kDefaultWorldSeed, edits);
    assert(readAll(file) == data);
    assert(readAll(other).size() == data.size());
    discard(other);

    bool threw = false;
    try {
        writeWorldFile(std::filesystem::temp_directory_path() / "csos_no_such_folder" / "world.sav", data);
    } catch (const std::exception&) {
        threw = true;
    }
    assert(threw);
    assert(loadWorld(file, kDefaultWorldSeed));
}

void testPlayerState(const std::filesystem::path& file)
{
    WorldEdits edits;
    edits.set({ 3, 100, 3 }, Blocks::Brick);
    edits.set({ -20, 70, 41 }, Blocks::Glowstone);

    PlayerState player;
    player.x = 1234.5625;
    player.y = 97.62;
    player.z = -8765.25;
    player.yaw = -2.75f;
    player.pitch = 0.4f;
    player.flying = true;
    player.selectedSlot = 4;
    player.hotbar = { Blocks::Grass, Blocks::Dirt,   Blocks::Stone, Blocks::Cobblestone, Blocks::Brick,
                      Blocks::Wood,  Blocks::Leaves, Blocks::Sand,  Blocks::Glowstone };
    player.timeOfDayHours = 17.25f;

    saveWorld(file, kDefaultWorldSeed, edits, player);
    auto loaded = loadWorldSave(file, kDefaultWorldSeed);
    assert(loaded && loaded->edits.size() == 2 && loaded->player);
    const PlayerState& back = *loaded->player;
    assert(back.x == player.x && back.y == player.y && back.z == player.z);
    assert(back.yaw == player.yaw && back.pitch == player.pitch && back.timeOfDayHours == player.timeOfDayHours);
    assert(back.flying && back.selectedSlot == 4 && back.hotbar == player.hotbar);
    assert(loadWorld(file, kDefaultWorldSeed)->size() == 2);

    saveWorld(file, kDefaultWorldSeed, edits);
    loaded = loadWorldSave(file, kDefaultWorldSeed);
    assert(loaded && loaded->edits.size() == 2 && !loaded->player);

    saveWorld(file, kDefaultWorldSeed, WorldEdits{}, player);
    loaded = loadWorldSave(file, kDefaultWorldSeed);
    assert(loaded && loaded->edits.size() == 0 && loaded->player && loaded->player->x == player.x);

    const std::string whole = encodeWorld(kDefaultWorldSeed, edits, player);
    const std::string bare = encodeWorld(kDefaultWorldSeed, edits);
    assert(whole.size() > bare.size() && whole.compare(0, bare.size(), bare) == 0);
    const auto loadsWithoutPlayer = [&](const std::string& bytes) {
        writeWorldFile(file, bytes);
        const auto result = loadWorldSave(file, kDefaultWorldSeed);
        return result && result->edits.size() == 2 && !result->player;
    };
    assert(loadsWithoutPlayer(whole.substr(0, whole.size() - 1)));
    assert(loadsWithoutPlayer(whole + "x"));
    PlayerState lost = player;
    lost.x = std::numeric_limits<double>::quiet_NaN();
    assert(loadsWithoutPlayer(encodeWorld(kDefaultWorldSeed, edits, lost)));
    lost = player;
    lost.y = 5000.0;
    assert(loadsWithoutPlayer(encodeWorld(kDefaultWorldSeed, edits, lost)));
    lost = player;
    lost.hotbar.push_back(60000);
    assert(loadsWithoutPlayer(encodeWorld(kDefaultWorldSeed, edits, lost)));

    lost = player;
    lost.selectedSlot = 200;
    writeWorldFile(file, encodeWorld(kDefaultWorldSeed, edits, lost));
    loaded = loadWorldSave(file, kDefaultWorldSeed);
    assert(loaded && loaded->player && loaded->player->selectedSlot == 0);

    writeWorldFile(file, bare + "junk!");
    assert(refuses(file, kDefaultWorldSeed));
    writeWorldFile(file, bare.substr(0, bare.size() - 3));
    assert(refuses(file, kDefaultWorldSeed));
    assert(readAll(file).size() == bare.size() - 3);
}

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
    assert(manager.editCount() == 0 && manager.unsavedColumns() == 0);
}
}

int main()
{
    testRaycast();
    testDiagonalNeighbour();
    testEditedChunksJumpTheQueue();
    const std::filesystem::path file = std::filesystem::temp_directory_path() / "csos_block_editing_smoke.sav";
    testPersistence();
    testDamagedSaves(file);
    testOutdatedSave(file);
    testEncodeThenWrite(file);
    testPlayerState(file);
    testRefusedEdits();
    discard(file);
    std::cout << "Block editing smoke passed\n";
    return 0;
}

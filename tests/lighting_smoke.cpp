// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/Lighting.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <random>

using namespace Engine::Voxel;

namespace {

int sky(const VoxelWorld& world, int x, int y, int z)
{
    return skyLightOf(world.getLight(x, y, z));
}

int blockLight(const VoxelWorld& world, int x, int y, int z)
{
    return blockLightOf(world.getLight(x, y, z));
}

// A flat world: stone up to y = 3, five by five columns of two sections each.
VoxelWorld makeFlatWorld(int columnsFrom = -2, int columnsTo = 2)
{
    VoxelWorld world;
    for (int cz = columnsFrom; cz <= columnsTo; ++cz)
        for (int cx = columnsFrom; cx <= columnsTo; ++cx)
            for (int cy = 0; cy <= 1; ++cy)
                world.ensureChunk({ cx, cy, cz });
    for (int z = columnsFrom * ChunkSize; z < (columnsTo + 1) * ChunkSize; ++z)
        for (int x = columnsFrom * ChunkSize; x < (columnsTo + 1) * ChunkSize; ++x)
            for (int y = 0; y <= 3; ++y)
                world.setBlock(x, y, z, Blocks::Stone);
    return world;
}

bool sameLight(const VoxelWorld& a, const VoxelWorld& b)
{
    for (const auto& [coord, chunk] : a.allChunks()) {
        const VoxelChunk* other = b.findChunk(coord);
        if (!other || chunk.lightData() != other->lightData())
            return false;
    }
    return true;
}

void openSkyIsFullAndGroundIsDark()
{
    VoxelWorld world = makeFlatWorld();
    Lighting::lightAll(world);
    assert(sky(world, 5, 4, 5) == 15);
    assert(sky(world, 5, 30, 5) == 15);
    assert(sky(world, 5, 3, 5) == 0);  // Inside stone.
    assert(blockLight(world, 5, 4, 5) == 0);
}

void roofKeepsTheDayOut()
{
    VoxelWorld world = makeFlatWorld();
    for (int z = 0; z <= 40; ++z)
        for (int x = 0; x <= 40; ++x)
            world.setBlock(x, 10, z, Blocks::Stone);
    Lighting::lightAll(world);

    // Far from every edge nothing of the sky arrives: the same at noon and at midnight.
    assert(sky(world, 20, 5, 20) == 0);
    assert(sky(world, 20, 9, 20) == 0);
    // Under the edge, light fades by one level per block.
    assert(sky(world, -1, 5, 20) == 15);
    assert(sky(world, 0, 5, 20) == 14);
    assert(sky(world, 1, 5, 20) == 13);
    assert(sky(world, 7, 5, 20) == 7);
    assert(sky(world, 13, 5, 20) == 1);
    assert(sky(world, 14, 5, 20) == 0);
    // On the roof it is full daylight.
    assert(sky(world, 20, 11, 20) == 15);
}

void leavesAndWaterFilterTheSky()
{
    VoxelWorld world = makeFlatWorld();
    world.setBlock(8, 12, 8, Blocks::Leaves);
    world.setBlock(8, 11, 8, Blocks::Leaves);
    // Walls keep the light that spreads in from the side out of the leaf column.
    for (int y = 11; y <= 12; ++y)
        for (const auto& [dx, dz] : { std::pair{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } })
            world.setBlock(8 + dx, y, 8 + dz, Blocks::Stone);
    for (int y = 4; y <= 8; ++y)
        world.setBlock(24, y, 24, Blocks::Water);
    // A water column beside open ground, closed in by walls so that only the
    // vertical filtering counts.
    for (int y = 4; y <= 8; ++y)
        for (const auto& [dx, dz] : { std::pair{ 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } })
            world.setBlock(24 + dx, y, 24 + dz, Blocks::Stone);
    Lighting::lightAll(world);

    assert(sky(world, 8, 13, 8) == 15);
    assert(sky(world, 8, 12, 8) == 14);  // In the first leaf block.
    assert(sky(world, 8, 11, 8) == 13);

    assert(sky(world, 24, 8, 24) == 14);  // Top water block.
    assert(sky(world, 24, 4, 24) == 10);  // Five blocks of water down.
}

void lampsLightTheirSurroundings()
{
    VoxelWorld world = makeFlatWorld();
    // An enclosed room, so that no sky reaches it.
    for (int x = 0; x <= 8; ++x)
        for (int z = 0; z <= 8; ++z)
            for (int y = 4; y <= 8; ++y)
                world.setBlock(x, y, z, Blocks::Stone);
    for (int x = 1; x <= 7; ++x)
        for (int z = 1; z <= 7; ++z)
            for (int y = 5; y <= 7; ++y)
                world.setBlock(x, y, z, Air);
    world.setBlock(4, 5, 4, Blocks::Glowstone);
    Lighting::lightAll(world);

    assert(blockLight(world, 4, 5, 4) == 15);
    assert(blockLight(world, 4, 6, 4) == 14);
    assert(blockLight(world, 4, 6, 6) == 12);
    assert(blockLight(world, 7, 7, 7) == 15 - 3 - 3 - 2);
    assert(sky(world, 4, 6, 4) == 0);
    assert(blockLight(world, 20, 6, 20) == 0);
}

// The incremental update after an edit must match lighting everything again.
void editsMatchFullRelight()
{
    VoxelWorld world = makeFlatWorld();
    for (int z = 0; z <= 30; ++z)
        for (int x = 0; x <= 30; ++x)
            world.setBlock(x, 10, z, Blocks::Stone);
    world.setBlock(15, 5, 15, Blocks::Glowstone);
    Lighting::lightAll(world);

    std::mt19937 random(7);
    const std::array<BlockId, 5> palette{ Air, Blocks::Stone, Blocks::Leaves, Blocks::Glowstone, Blocks::Water };
    for (int step = 0; step < 60; ++step) {
        const int x = static_cast<int>(random() % 50) - 10;
        const int y = 4 + static_cast<int>(random() % 10);
        const int z = static_cast<int>(random() % 50) - 10;
        world.setBlock(x, y, z, palette[random() % palette.size()]);
        Lighting::updateAfterEdit(world, x, y, z);
    }

    VoxelWorld reference = world;
    Lighting::lightAll(reference);
    assert(sameLight(world, reference));
}

// Columns that arrive one after another end up lit like a world lit in one go.
void columnsArrivingOneByOneMatchFullRelight()
{
    const auto addColumn = [](VoxelWorld& world, int cx, int cz) {
        for (int cy = 0; cy <= 1; ++cy)
            world.ensureChunk({ cx, cy, cz });
        for (int z = cz * ChunkSize; z < (cz + 1) * ChunkSize; ++z) {
            for (int x = cx * ChunkSize; x < (cx + 1) * ChunkSize; ++x) {
                const int height = 3 + (x * 7 + z * 13 + 100) % 5;
                for (int y = 0; y <= height; ++y)
                    world.setBlock(x, y, z, Blocks::Stone);
                // Walls and roofs, so that light has to find its way around corners.
                if (x % 9 == 0 && z % 5 != 0)
                    for (int y = 6; y <= 12; ++y)
                        world.setBlock(x, y, z, Blocks::Stone);
                if (x % 4 != 1 && z % 6 != 1)
                    world.setBlock(x, 13, z, Blocks::Stone);
            }
        }
        if (cx == 0 && cz == 0)
            world.setBlock(3, 8, 3, Blocks::Glowstone);
    };

    const std::array<std::pair<int, int>, 9> order{
        { { 0, 0 }, { 1, 0 }, { -1, 1 }, { 0, 1 }, { 1, 1 }, { -1, -1 }, { 0, -1 }, { 1, -1 }, { -1, 0 } }
    };
    VoxelWorld incremental;
    VoxelWorld reference;
    for (const auto& [cx, cz] : order) {
        addColumn(incremental, cx, cz);
        Lighting::lightColumn(incremental, cx, cz);
        addColumn(reference, cx, cz);
    }
    Lighting::lightAll(reference);
    assert(sameLight(incremental, reference));
}

void meshCarriesSmoothLight()
{
    VoxelWorld world = makeFlatWorld(-2, 4);
    for (int z = 0; z <= 60; ++z)
        for (int x = 0; x <= 60; ++x)
            world.setBlock(x, 10, z, Blocks::Stone);
    Lighting::lightAll(world);

    // Stone under the middle of the roof: every top face vertex is dark.
    const VoxelMeshData dark = GreedyMesher::build(world, { 1, 0, 1 });
    assert(!dark.empty());
    std::uint8_t darkestMax = 0;
    for (const VoxelVertex& vertex : dark.vertices)
        if (vertex.normal.y > 0.5f && vertex.position.y < 5.5f)  // The ground, not the roof above it.
            darkestMax = std::max(darkestMax, vertex.skyLight);
    // Chunk (1, 0, 1) spans x and z 16..31: a floor below the roof, 16 or more blocks from its edge.
    assert(darkestMax == 0);

    // The open ground outside the roof is full sky.
    const VoxelMeshData open = GreedyMesher::build(world, { -2, 0, -2 });
    for (const VoxelVertex& vertex : open.vertices)
        if (vertex.normal.y > 0.5f && vertex.position.y > 3.5f)
            assert(vertex.skyLight == 255 && vertex.blockLight == 0);

    // Along the roof edge the corners differ, so the light fades smoothly.
    const VoxelMeshData edge = GreedyMesher::build(world, { 0, 0, 0 });
    std::uint8_t lowest = 255;
    std::uint8_t highest = 0;
    for (const VoxelVertex& vertex : edge.vertices) {
        if (vertex.normal.y < 0.5f || vertex.position.y < 3.5f || vertex.position.y > 5.5f)
            continue;
        lowest = std::min(lowest, vertex.skyLight);
        highest = std::max(highest, vertex.skyLight);
    }
    assert(highest > lowest);
}

void breakingARoofLetsTheLightIn()
{
    ChunkManager manager(1);
    manager.initializeStarterWorld(0x1234u);
    manager.loadAround({ 0, 0, 0 }, 3);

    // Build a closed box high above the ground, so that nothing around it is in the way.
    const int x0 = 4;
    const int z0 = 4;
    for (int x = x0; x <= x0 + 6; ++x)
        for (int z = z0; z <= z0 + 6; ++z)
            for (int y = 100; y <= 104; ++y)
                manager.setBlock(x, y, z, Blocks::Stone);
    for (int x = x0 + 1; x <= x0 + 5; ++x)
        for (int z = z0 + 1; z <= z0 + 5; ++z)
            for (int y = 101; y <= 103; ++y)
                manager.setBlock(x, y, z, Air);

    const auto lightAt = [&](int x, int y, int z) { return skyLightOf(manager.getLight(x, y, z)); };
    assert(lightAt(x0 + 3, 102, z0 + 3) == 0);
    manager.setBlock(x0 + 3, 104, z0 + 3, Air);  // Open the roof.
    assert(lightAt(x0 + 3, 102, z0 + 3) == 15);
    assert(lightAt(x0 + 1, 102, z0 + 1) > 0);
    manager.setBlock(x0 + 3, 104, z0 + 3, Blocks::Stone);  // Close it again.
    assert(lightAt(x0 + 3, 102, z0 + 3) == 0);
    assert(lightAt(x0 + 1, 102, z0 + 1) == 0);
}

// Many edits lit in one pass give the light that a full relight of the result gives.
void batchedEditsMatchFullRelight()
{
    std::mt19937 random(2024);
    for (int round = 0; round < 6; ++round) {
        VoxelWorld world = makeFlatWorld();
        Lighting::lightAll(world);
        const BlockId palette[]{ Blocks::Stone, Blocks::Leaves, Blocks::Glowstone, Blocks::Water, Air, Air };
        int minX = 1000;
        int maxX = -1000;
        int minZ = 1000;
        int maxZ = -1000;
        for (int i = 0; i < 40; ++i) {
            const int x = static_cast<int>(random() % 25) - 12;
            const int z = static_cast<int>(random() % 25) - 12;
            const int y = 2 + static_cast<int>(random() % 12);
            world.setBlock(x, y, z, palette[random() % std::size(palette)]);
            minX = std::min(minX, x);
            maxX = std::max(maxX, x);
            minZ = std::min(minZ, z);
            maxZ = std::max(maxZ, z);
        }
        Lighting::updateAfterEdits(world, minX, minZ, maxX, maxZ);

        VoxelWorld reference = world;
        Lighting::lightAll(reference);
        assert(sameLight(world, reference));
        assert(sameLight(reference, world));
    }
}

// The chunk manager lights edits made with LightUpdate::Later when asked to, to the same result as
// lighting each one at once, and marks the same chunks for meshing.
void deferredLightingMatchesImmediate()
{
    ChunkManager immediate(1);
    ChunkManager deferred(1);
    immediate.initializeStarterWorld(0x4242u);
    deferred.initializeStarterWorld(0x4242u);
    immediate.loadAround({ 0, 0, 0 }, 3);
    deferred.loadAround({ 0, 0, 0 }, 3);

    std::mt19937 random(7);
    const BlockId palette[]{ Blocks::Stone, Blocks::Glowstone, Blocks::Leaves, Air, Air };
    for (int i = 0; i < 60; ++i) {
        const int x = static_cast<int>(random() % 30) - 15;
        const int z = static_cast<int>(random() % 30) - 15;
        const int y = 90 + static_cast<int>(random() % 20);
        const BlockId id = palette[random() % std::size(palette)];
        immediate.setBlock(x, y, z, id);
        deferred.setBlock(x, y, z, id, ChunkManager::LightUpdate::Later);
    }
    deferred.updateLight();
    deferred.updateLight();  // Nothing left to do.

    for (int y = 60; y <= 130; ++y)
        for (int z = -24; z <= 24; ++z)
            for (int x = -24; x <= 24; ++x) {
                assert(immediate.getBlock(x, y, z) == deferred.getBlock(x, y, z));
                assert(immediate.getLight(x, y, z) == deferred.getLight(x, y, z));
            }
    assert(immediate.editCount() == deferred.editCount());
}

// Edits outside the world and in columns that are not loaded are refused, and leave nothing behind.
void editsOutsideTheLoadedWorldAreRefused()
{
    ChunkManager manager(1);
    manager.initializeStarterWorld(0x99u);
    manager.updateStreaming({ 0, 0, 0 }, 1, 0);
    const std::size_t chunksBefore = manager.debugStats().activeChunks;
    const std::uint64_t editsBefore = manager.editCount();

    assert(!manager.setBlock(0, WorldMaxY + 1, 0, Blocks::Stone));
    assert(!manager.setBlock(0, WorldMinY - 1, 0, Blocks::Stone));
    assert(!manager.setBlock(WorldBorderBlocks + 1, 70, 0, Blocks::Stone));
    // A column far from anything that is loaded.
    assert(!manager.isColumnLoaded(500, 500));
    assert(!manager.setBlock(500 * ChunkSize, 70, 500 * ChunkSize, Blocks::Stone));
    assert(manager.getBlock(500 * ChunkSize, 70, 500 * ChunkSize) == Air);

    assert(manager.debugStats().activeChunks == chunksBefore);
    assert(manager.editCount() == editsBefore);
    assert(manager.edits().size() == 0);
}

}  // namespace

int main()
{
    openSkyIsFullAndGroundIsDark();
    roofKeepsTheDayOut();
    leavesAndWaterFilterTheSky();
    lampsLightTheirSurroundings();
    editsMatchFullRelight();
    columnsArrivingOneByOneMatchFullRelight();
    meshCarriesSmoothLight();
    breakingARoofLetsTheLightIn();
    batchedEditsMatchFullRelight();
    deferredLightingMatchesImmediate();
    editsOutsideTheLoadedWorldAreRefused();
    std::cout << "Lighting smoke passed\n";
    return 0;
}

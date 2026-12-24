#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/DungeonBuilder.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <iostream>

using namespace Engine::Voxel;

namespace {
bool isLog(BlockId id)
{
    return id == Blocks::Wood || id == Blocks::BirchWood || id == Blocks::PineWood;
}

bool isLeaves(BlockId id)
{
    return id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves;
}

bool touchesTree(const VoxelWorld& world, int x, int y, int z)
{
    constexpr Int3 kNeighbours[] = { { -1, 0, 0 }, { 1, 0, 0 }, { 0, -1, 0 }, { 0, 1, 0 }, { 0, 0, -1 }, { 0, 0, 1 } };
    for (const Int3 offset : kNeighbours) {
        const BlockId id = world.getBlock(x + offset.x, y + offset.y, z + offset.z);
        if (isLog(id) || isLeaves(id))
            return true;
    }
    return false;
}
}

int main()
{
    static_assert(blockDefinition(Blocks::Grass).name == "grass");
    static_assert(blockDefinition(Blocks::Granite).name == "granite");
    static_assert(!blockDefinition(Air).occludesFaces && !blockDefinition(Air).solid);
    static_assert(!isRegisteredBlock(Blocks::LastBlock + 1));

    assert(floorDiv(-1, ChunkSize) == -1);
    assert(floorMod(-1, ChunkSize) == ChunkSize - 1);
    VoxelWorld world;
    assert(world.setBlock(-1, 0, -1, Blocks::Stone));
    assert(world.getBlock(-1, 0, -1) == Blocks::Stone);
    assert(world.findChunk({ -1, 0, -1 }) != nullptr);

    VoxelWorld oneBlock;
    oneBlock.setBlock(0, 0, 0, Blocks::Stone);
    VoxelMeshData cube = GreedyMesher::build(oneBlock, { 0, 0, 0 });
    assert(cube.vertices.size() == 24);
    assert(cube.indices.size() == 36);

    VoxelWorld grassBlock;
    grassBlock.setBlock(0, 0, 0, Blocks::Grass);
    const VoxelMeshData grassCube = GreedyMesher::build(grassBlock, { 0, 0, 0 });
    bool sawGrassTop = false, sawGrassSide = false, sawGrassBottom = false;
    for (std::size_t face = 0; face < grassCube.vertices.size(); face += 4) {
        const VoxelVertex& v = grassCube.vertices[face];
        if (v.normal.y > 0.5f)
            sawGrassTop |= v.textureTile == static_cast<std::uint32_t>(BlockTile::GrassTop);
        else if (v.normal.y < -0.5f)
            sawGrassBottom |= v.textureTile == static_cast<std::uint32_t>(BlockTile::Dirt);
        else
            sawGrassSide |= v.textureTile == static_cast<std::uint32_t>(BlockTile::GrassSide);
    }
    assert(sawGrassTop && sawGrassSide && sawGrassBottom);

    VoxelWorld twoBlocks;
    twoBlocks.setBlock(0, 0, 0, Blocks::Stone);
    twoBlocks.setBlock(1, 0, 0, Blocks::Stone);
    VoxelMeshData cuboid = GreedyMesher::build(twoBlocks, { 0, 0, 0 });
    assert(cuboid.vertices.size() == 24);
    assert(cuboid.indices.size() == 36);

    VoxelWorld waterPair;
    waterPair.setBlock(0, 0, 0, Blocks::Water);
    waterPair.setBlock(1, 0, 0, Blocks::Water);
    const auto waterMesh = GreedyMesher::build(waterPair, { 0, 0, 0 });
    assert(waterMesh.indices.empty());
    assert(!waterMesh.empty());
    float lowestSurface = 2.0f;
    float highestSurface = 0.0f;
    for (const std::uint32_t index : waterMesh.waterIndices) {
        const VoxelVertex& vertex = waterMesh.vertices[index];
        assert(!(std::abs(vertex.normal.x) > 0.5f && vertex.position.x == 1.0f));
        if (vertex.normal.y > 0.5f) {
            lowestSurface = std::min(lowestSurface, vertex.position.y);
            highestSurface = std::max(highestSurface, vertex.position.y);
        }
    }
    assert(highestSurface < 14.0f / 16.0f);
    assert(lowestSurface < highestSurface && lowestSurface > 0.5f);

    VoxelWorld waterColumn;
    waterColumn.setBlock(0, 0, 0, Blocks::Water);
    waterColumn.setBlock(0, 1, 0, Blocks::Water);
    const auto columnMesh = GreedyMesher::build(waterColumn, { 0, 0, 0 });
    bool sawTop = false;
    for (const std::uint32_t index : columnMesh.waterIndices) {
        const VoxelVertex& vertex = columnMesh.vertices[index];
        if (vertex.normal.y > 0.5f) {
            assert(vertex.position.y <= 2.0f && vertex.position.y > 1.0f);
            sawTop = true;
        }
    }
    assert(sawTop);

    const auto countWater = [](const VoxelMeshData& mesh) {
        std::pair<int, int> counts{ 0, 0 };
        for (std::size_t i = 0; i < mesh.waterIndices.size(); i += 6) {
            if (mesh.vertices[mesh.waterIndices[i]].normal.y > 0.5f)
                ++counts.first;
            else
                ++counts.second;
        }
        return counts;
    };
    VoxelWorld pool;
    for (int z = 0; z < 6; ++z) {
        for (int x = 0; x < 6; ++x) {
            pool.setBlock(x + 2, 0, z + 2, Blocks::Sand);
            pool.setBlock(x + 2, 1, z + 2, Blocks::Water);
        }
    }
    const auto poolMesh = GreedyMesher::build(pool, { 0, 0, 0 });
    {
        const auto [surfaceQuads, wallQuads] = countWater(poolMesh);
        assert(surfaceQuads == 1 + 20);
        assert(wallQuads == 4 * 6);
    }
    assert(!poolMesh.indices.empty() && poolMesh.indices.size() % 3 == 0);
    for (const std::uint32_t index : poolMesh.waterIndices)
        assert(poolMesh.vertices[index].textureTile == static_cast<std::uint32_t>(BlockTile::Water));
    for (const std::uint32_t index : poolMesh.indices)
        assert(poolMesh.vertices[index].textureTile != static_cast<std::uint32_t>(BlockTile::Water));

    {
        VoxelWorld edge;
        for (int z = 0; z < 6; ++z) {
            for (int x = 0; x < 6; ++x) {
                edge.setBlock(x, 0, z, Blocks::Sand);
                edge.setBlock(x, 1, z, Blocks::Water);
            }
        }
        assert(countWater(GreedyMesher::build(edge, { 0, 0, 0 })).second == 2 * 6);
        assert(GreedyMesher::build(edge, { 0, 0, 0 }).waterIndices.size() > 0);
        edge.ensureChunk({ -1, 0, 0 });
        assert(countWater(GreedyMesher::build(edge, { 0, 0, 0 })).second == 3 * 6);
        edge.ensureChunk({ 0, 0, -1 });
        assert(countWater(GreedyMesher::build(edge, { 0, 0, 0 })).second == 4 * 6);
        VoxelWorld high;
        high.setBlock(0, 1, 0, Blocks::Water);
        high.ensureChunk({ -1, 5, 0 });
        const auto highMesh = GreedyMesher::build(high, { 0, 0, 0 });
        int walls = 0;
        for (std::size_t i = 0; i < highMesh.waterIndices.size(); i += 6)
            walls += highMesh.vertices[highMesh.waterIndices[i]].normal.x < -0.5f ? 1 : 0;
        assert(walls == 1);
    }

    VoxelWorld lake;
    for (int z = -1; z < 7; ++z) {
        for (int x = -1; x < 7; ++x) {
            lake.setBlock(x + 1, 0, z + 1, Blocks::Stone);
            const bool rim = x < 0 || z < 0 || x > 5 || z > 5;
            lake.setBlock(x + 1, 1, z + 1, rim ? Blocks::Stone : Blocks::Water);
        }
    }
    const auto lakeMesh = GreedyMesher::build(lake, { 0, 0, 0 });
    assert(lakeMesh.waterIndices.size() == (1 + 20) * 6);
    for (const std::uint32_t index : lakeMesh.waterIndices)
        assert(lakeMesh.vertices[index].position.y == 1.0f + 14.0f / 16.0f);

    {
        VoxelWorld slope;
        slope.setBlock(0, 0, 0, Blocks::Stone);
        slope.setBlock(1, 0, 0, Blocks::Stone);
        slope.setBlock(2, 0, 0, Blocks::Stone);
        slope.setBlock(0, 1, 0, Blocks::Water);
        slope.setBlock(1, 1, 0, flowingWater(4));
        slope.setBlock(2, 1, 0, flowingWater(1));
        const auto slopeMesh = GreedyMesher::build(slope, { 0, 0, 0 });
        float tallest = 0.0f;
        float shortest = 9.0f;
        for (const std::uint32_t index : slopeMesh.waterIndices) {
            const VoxelVertex& vertex = slopeMesh.vertices[index];
            if (vertex.normal.y > 0.5f) {
                tallest = std::max(tallest, vertex.position.y - 1.0f);
                shortest = std::min(shortest, vertex.position.y - 1.0f);
            }
        }
        assert(tallest > shortest);
        assert(tallest <= 14.0f / 16.0f && shortest >= 1.0f / 16.0f);

        VoxelWorld fall;
        fall.setBlock(0, 0, 0, Blocks::Stone);
        fall.setBlock(0, 1, 0, Blocks::Stone);
        fall.setBlock(0, 2, 0, Blocks::FallingWater);
        fall.setBlock(0, 3, 0, Blocks::FallingWater);
        const auto fallMesh = GreedyMesher::build(fall, { 0, 0, 0 });
        for (const std::uint32_t index : fallMesh.waterIndices) {
            const VoxelVertex& vertex = fallMesh.vertices[index];
            if (vertex.normal.y > 0.5f)
                assert(vertex.position.y == 4.0f - 2.0f / 16.0f || vertex.position.y >= 3.0f);
        }
    }

    VoxelWorld basin;
    for (int z = 0; z < 3; ++z) {
        for (int x = 0; x < 3; ++x) {
            basin.setBlock(x, 0, z, Blocks::Sand);
            for (int y = 1; y <= 3; ++y)
                basin.setBlock(x, y, z, Blocks::Water);
        }
    }
    const auto basinMesh = GreedyMesher::build(basin, { 0, 0, 0 });
    int surfaceVertices = 0;
    for (const std::uint32_t index : basinMesh.waterIndices) {
        const VoxelVertex& vertex = basinMesh.vertices[index];
        if (vertex.normal.y > 0.5f) {
            assert(vertex.position.y > 3.5f && vertex.position.y <= 3.0f + 14.0f / 16.0f);
            assert(vertex.waterDepth == 3);
            ++surfaceVertices;
        } else {
            assert(vertex.waterDepth == kWaterDepthCap);
        }
    }
    assert(surfaceVertices > 0);

    VoxelWorld shallow;
    for (int z = 0; z < 3; ++z) {
        for (int x = 0; x < 3; ++x) {
            shallow.setBlock(x, 0, z, Blocks::Sand);
            for (int y = 1; y <= 2; ++y)
                shallow.setBlock(x, y, z, Blocks::Water);
        }
    }
    const auto shallowMesh = GreedyMesher::build(shallow, { 0, 0, 0 });
    int shallowVertices = 0;
    for (const std::uint32_t index : shallowMesh.waterIndices) {
        const VoxelVertex& vertex = shallowMesh.vertices[index];
        if (vertex.normal.y <= 0.5f)
            continue;
        const bool shore = vertex.position.x == 0.0f || vertex.position.x == 3.0f || vertex.position.z == 0.0f || vertex.position.z == 3.0f;
        assert(vertex.waterDepth == (shore ? 0 : 2));
        ++shallowVertices;
    }
    assert(shallowVertices > 0);

    VoxelWorld roofed;
    for (int z = 0; z < 7; ++z) {
        for (int x = 0; x < 7; ++x) {
            roofed.setBlock(x, 0, z, Blocks::Sand);
            for (int y = 1; y <= 3; ++y)
                roofed.setBlock(x, y, z, Blocks::Water);
        }
    }
    for (int z = 2; z <= 4; ++z)
        for (int x = 2; x <= 4; ++x)
            roofed.setBlock(x, 4, z, Blocks::Wood);
    const auto roofedMesh = GreedyMesher::build(roofed, { 0, 0, 0 });
    int coveredSurface = 0;
    for (const std::uint32_t index : roofedMesh.waterIndices) {
        const VoxelVertex& vertex = roofedMesh.vertices[index];
        if (vertex.normal.y > 0.5f && vertex.position.x == 3.0f && vertex.position.z == 3.0f && vertex.position.y < 4.0f)
            ++coveredSurface;
    }
    assert(coveredSurface > 0);

    VoxelWorld walled;
    for (int z = 0; z < 5; ++z) {
        for (int x = 0; x < 5; ++x) {
            walled.setBlock(x, 0, z, Blocks::Sand);
            for (int y = 1; y <= 4; ++y)
                walled.setBlock(x, y, z, x == 2 && z == 2 ? Blocks::Dirt : Blocks::Water);
        }
    }
    const auto walledMesh = GreedyMesher::build(walled, { 0, 0, 0 });
    int nearWall = 0;
    for (const std::uint32_t index : walledMesh.waterIndices) {
        const VoxelVertex& vertex = walledMesh.vertices[index];
        if (vertex.normal.y <= 0.5f)
            continue;
        if (vertex.position.x >= 2.0f && vertex.position.x <= 3.0f && vertex.position.z >= 2.0f && vertex.position.z <= 3.0f) {
            assert(vertex.waterDepth >= kShoreDepth);
            ++nearWall;
        }
    }
    assert(nearWall > 0);

    int bedVertices = 0;
    for (const std::uint32_t index : basinMesh.indices) {
        const VoxelVertex& vertex = basinMesh.vertices[index];
        if (vertex.normal.y > 0.5f) {
            assert(vertex.waterDepth == 1 + 3);
            ++bedVertices;
        } else {
            assert(vertex.waterDepth == 0);
        }
    }
    assert(bedVertices > 0);
    {
        VoxelWorld deep;
        for (int y = 0; y < 8; ++y)
            deep.setBlock(0, y, 0, y == 0 ? Blocks::Sand : Blocks::Water);
        const auto deepMesh = GreedyMesher::build(deep, { 0, 0, 0 });
        for (const std::uint32_t index : deepMesh.indices) {
            const VoxelVertex& vertex = deepMesh.vertices[index];
            if (vertex.normal.y > 0.5f)
                assert(vertex.waterDepth == 1 + kSubmergedCap);
        }
    }

    VoxelWorld dirtyWorld;
    auto& dirtyLeft = dirtyWorld.ensureChunk({ 0, 0, 0 });
    auto& dirtyRight = dirtyWorld.ensureChunk({ 1, 0, 0 });
    dirtyLeft.clearDirty();
    dirtyRight.clearDirty();
    dirtyWorld.setBlock(ChunkSize - 1, 2, 2, Blocks::Stone);
    assert(dirtyLeft.dirtyMesh());
    assert(dirtyRight.dirtyMesh());

    VoxelWorld diagonalAoWorld;
    auto& diagonalCenter = diagonalAoWorld.ensureChunk({ 0, 0, 0 });
    auto& diagonalNeighbour = diagonalAoWorld.ensureChunk({ 1, 0, 1 });
    diagonalCenter.clearDirty();
    diagonalNeighbour.clearDirty();
    const std::uint64_t diagonalTokenBefore = diagonalAoWorld.meshRevisionToken({ 1, 0, 1 });
    assert(diagonalAoWorld.setBlock(ChunkSize - 1, 2, ChunkSize - 1, Blocks::Stone));
    assert(diagonalCenter.dirtyMesh());
    assert(diagonalNeighbour.dirtyMesh());
    assert(diagonalAoWorld.meshRevisionToken({ 1, 0, 1 }) != diagonalTokenBefore);

    VoxelWorld xyzCornerWorld;
    auto& xyzCenter = xyzCornerWorld.ensureChunk({ 0, 0, 0 });
    auto& xyzCorner = xyzCornerWorld.ensureChunk({ 1, 1, 1 });
    xyzCenter.clearDirty();
    xyzCorner.clearDirty();
    const std::uint64_t xyzTokenBefore = xyzCornerWorld.meshRevisionToken({ 1, 1, 1 });
    assert(xyzCornerWorld.setBlock(ChunkSize - 1, ChunkSize - 1, ChunkSize - 1, Blocks::Stone));
    assert(xyzCenter.dirtyMesh());
    assert(xyzCorner.dirtyMesh());
    assert(xyzCornerWorld.meshRevisionToken({ 1, 1, 1 }) != xyzTokenBefore);

    VoxelWorld seamWorld;
    seamWorld.setBlock(ChunkSize - 1, 0, 0, Blocks::Stone);
    seamWorld.setBlock(ChunkSize, 0, 0, Blocks::Stone);
    const auto left = GreedyMesher::build(seamWorld, { 0, 0, 0 });
    const auto right = GreedyMesher::build(seamWorld, { 1, 0, 0 });
    assert(left.indices.size() == 30);
    assert(right.indices.size() == 30);

    VoxelWorld borderWorld;
    borderWorld.setBlock(ChunkSize - 1, 0, 0, Blocks::Stone);
    borderWorld.ensureChunk({ 1, 0, 0 });
    assert(GreedyMesher::build(borderWorld, { 0, 0, 0 }).indices.size() == 36);
    assert(GreedyMesher::build(borderWorld, { 1, 0, 0 }).empty());

    OverworldConfig config;
    config.seed = 123456u;

    int firstColumnX = 0;
    int firstColumnZ = 0;
    {
        bool found = false;
        for (int radius = 0; radius < 60 && !found; ++radius) {
            for (int j = -radius; j <= radius && !found; j += 2) {
                for (int i = -radius; i <= radius && !found; i += 2) {
                    if (std::max(std::abs(i), std::abs(j)) != radius)
                        continue;
                    VoxelWorld trial;
                    WorldGenerationStats trialStats;
                    for (int dz = 0; dz < 2; ++dz)
                        for (int dx = 0; dx < 2; ++dx)
                            trialStats += generateColumn(trial, config, i + dx, j + dz);
                    if (trialStats.treesCreated >= 4) {
                        firstColumnX = i;
                        firstColumnZ = j;
                        found = true;
                    }
                }
            }
        }
        assert(found);
    }
    const Int3 forwardOrder[] = { { firstColumnX, 0, firstColumnZ },
                                  { firstColumnX + 1, 0, firstColumnZ },
                                  { firstColumnX, 0, firstColumnZ + 1 },
                                  { firstColumnX + 1, 0, firstColumnZ + 1 } };
    VoxelWorld generatedA;
    VoxelWorld generatedB;
    WorldGenerationStats statsA;
    WorldGenerationStats statsB;
    for (int i = 0; i < 4; ++i) {
        statsA += generateColumn(generatedA, config, forwardOrder[i].x, forwardOrder[i].z);
        statsB += generateColumn(generatedB, config, forwardOrder[3 - i].x, forwardOrder[3 - i].z);
    }
    assert(statsA.chunksCreated >= 4 * 5);
    assert(statsA.blocksWritten == statsB.blocksWritten);
    assert(statsA.treesCreated == statsB.treesCreated && statsA.treesCreated >= 4);
    assert(generatedA.chunkCount() == generatedB.chunkCount());
    assert(generatedA.blockCount() == generatedB.blockCount());
    assert(generatedA.blockCount() > 0);
    for (int z = firstColumnZ * ChunkSize; z < (firstColumnZ + 2) * ChunkSize; ++z) {
        for (int x = firstColumnX * ChunkSize; x < (firstColumnX + 2) * ChunkSize; ++x) {
            for (int y = WorldMinY; y < 256; ++y)
                assert(generatedA.getBlock(x, y, z) == generatedB.getBlock(x, y, z));
        }
    }
    assert(generateColumn(generatedA, config, firstColumnX, firstColumnZ).chunksCreated == 0);
    const VoxelMeshData terrainChunk = GreedyMesher::build(generatedA, { firstColumnX, -1, firstColumnZ });
    assert(!terrainChunk.empty());

    const auto blueprint = makeCryptBlueprint();
    const std::size_t dungeonBlocks = buildDungeon(generatedA, blueprint, { 40, 24, 40 });
    assert(dungeonBlocks > 0);
    assert(blueprint.width() >= 10 && blueprint.depth() >= 10);
    assert(generatedA.getBlock(40, 24, 40) == blueprint.floorBlock);
    assert(generatedA.getBlock(40, 25, 40) == blueprint.wallBlock);

    VoxelWorld starterWorld;
    const StarterWorldStats starterStats = buildStarterWorld(starterWorld);
    assert(starterStats.chunks >= 50);
    assert(starterStats.blocks > 0);
    assert(starterStats.cryptBlocksPlaced > 0);
    const StarterPlan plan = planStarterWorld();
    assert(starterStats.spawnX == plan.spawnX && starterStats.spawnZ == plan.spawnZ);
    assert(starterStats.cryptX == plan.cryptX && starterStats.cryptZ == plan.cryptZ);
    assert(starterStats.spawnGroundY > WorldMinY);
    assert(starterWorld.getBlock(starterStats.spawnX, starterStats.spawnGroundY + 1, starterStats.spawnZ) == Air);
    assert(starterWorld.getBlock(starterStats.spawnX, starterStats.spawnGroundY + 2, starterStats.spawnZ) == Air);

    const int playerFootprintMinX = starterStats.spawnX - 1;
    const int playerFootprintMaxX = starterStats.spawnX;
    const int playerFootprintMinZ = starterStats.spawnZ - 1;
    const int playerFootprintMaxZ = starterStats.spawnZ;
    for (int z = playerFootprintMinZ; z <= playerFootprintMaxZ; ++z) {
        for (int x = playerFootprintMinX; x <= playerFootprintMaxX; ++x) {
            assert(starterWorld.getBlock(x, starterStats.spawnGroundY + 1, z) == Air);
            assert(starterWorld.getBlock(x, starterStats.spawnGroundY + 2, z) == Air);
        }
    }
    for (int z = starterStats.spawnZ - 4; z <= starterStats.spawnZ + 4; ++z) {
        for (int x = starterStats.spawnX - 4; x <= starterStats.spawnX + 4; ++x) {
            for (int y = starterStats.spawnGroundY + 1; y <= starterStats.spawnGroundY + 24; ++y) {
                const BlockId id = starterWorld.getBlock(x, y, z);
                assert(!isLog(id) && !isLeaves(id));
            }
        }
    }
    const DungeonBlueprint crypt = makeCryptBlueprint();
    for (int z = starterStats.cryptZ - 2; z < starterStats.cryptZ + crypt.depth() + 2; ++z) {
        for (int x = starterStats.cryptX - 2; x < starterStats.cryptX + crypt.width() + 2; ++x) {
            for (int y = starterStats.cryptFloorY; y <= WorldMaxY; ++y) {
                const BlockId id = starterWorld.getBlock(x, y, z);
                if (isLog(id) || isLeaves(id))
                    assert(touchesTree(starterWorld, x, y, z));
            }
        }
    }
    std::size_t starterVertices = 0;
    std::size_t starterIndices = 0;
    for (const Int3 coordinate : starterWorld.chunkCoordinates()) {
        const VoxelMeshData chunkMesh = GreedyMesher::build(starterWorld, coordinate);
        starterVertices += chunkMesh.vertices.size();
        starterIndices += chunkMesh.indices.size();
        for (const std::uint32_t index : chunkMesh.indices)
            assert(index < chunkMesh.vertices.size());
    }
    assert(starterVertices > 0 && starterIndices > 0);

    std::cout << "Voxel world smoke passed: chunks=" << generatedA.chunkCount() << " blocks=" << generatedA.blockCount()
              << " cubeTriangles=" << cube.triangleCount() << " mergedCuboidTriangles=" << cuboid.triangleCount()
              << " terrainTriangles=" << terrainChunk.triangleCount() << " dungeonBlocks=" << dungeonBlocks
              << " starterWorldBlocks=" << starterStats.blocks << " starterWorldTriangles=" << starterIndices / 3 << '\n';
    return 0;
}

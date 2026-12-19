// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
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

}  // namespace

int main()
{
    static_assert(blockDefinition(Blocks::Grass).name == "grass");
    static_assert(blockDefinition(Blocks::Granite).name == "granite");
    static_assert(!blockDefinition(Air).occludesFaces && !blockDefinition(Air).solid);
    static_assert(!isRegisteredBlock(Blocks::LastBlock + 1));

    // Negative world coordinates map to the expected chunk and local voxel.
    assert(floorDiv(-1, ChunkSize) == -1);
    assert(floorMod(-1, ChunkSize) == ChunkSize - 1);
    VoxelWorld world;
    assert(world.setBlock(-1, 0, -1, Blocks::Stone));
    assert(world.getBlock(-1, 0, -1) == Blocks::Stone);
    assert(world.findChunk({ -1, 0, -1 }) != nullptr);

    // A solid single block emits six visible quads, not twelve hidden triangles.
    VoxelWorld oneBlock;
    oneBlock.setBlock(0, 0, 0, Blocks::Stone);
    VoxelMeshData cube = GreedyMesher::build(oneBlock, { 0, 0, 0 });
    assert(cube.vertices.size() == 24);
    assert(cube.indices.size() == 36);

    // Block faces carry a stable atlas tile independent of repeated UVs.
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

    // Two adjacent cubes merge to the six faces of a cuboid.
    VoxelWorld twoBlocks;
    twoBlocks.setBlock(0, 0, 0, Blocks::Stone);
    twoBlocks.setBlock(1, 0, 0, Blocks::Stone);
    VoxelMeshData cuboid = GreedyMesher::build(twoBlocks, { 0, 0, 0 });
    assert(cuboid.vertices.size() == 24);
    assert(cuboid.indices.size() == 36);

    // Water cells beside each other draw no face between them, and a water surface stands lower than its block:
    // a source reaches 14/16, and sinks further towards a corner that has air around it.
    VoxelWorld waterPair;
    waterPair.setBlock(0, 0, 0, Blocks::Water);
    waterPair.setBlock(1, 0, 0, Blocks::Water);
    const auto waterMesh = GreedyMesher::build(waterPair, { 0, 0, 0 });
    // Water is drawn separately, with blending.
    assert(waterMesh.indices.empty());
    assert(!waterMesh.empty());
    float lowestSurface = 2.0f;
    float highestSurface = 0.0f;
    for (const std::uint32_t index : waterMesh.waterIndices) {
        const VoxelVertex& vertex = waterMesh.vertices[index];
        // Nothing is drawn where the two blocks touch.
        assert(!(std::abs(vertex.normal.x) > 0.5f && vertex.position.x == 1.0f));
        if (vertex.normal.y > 0.5f) {
            lowestSurface = std::min(lowestSurface, vertex.position.y);
            highestSurface = std::max(highestSurface, vertex.position.y);
        }
    }
    assert(highestSurface < 14.0f / 16.0f);
    assert(lowestSurface < highestSurface && lowestSurface > 0.5f);

    // A full column of water is as high as the block, with water above it.
    VoxelWorld waterColumn;
    waterColumn.setBlock(0, 0, 0, Blocks::Water);
    waterColumn.setBlock(0, 1, 0, Blocks::Water);
    const auto columnMesh = GreedyMesher::build(waterColumn, { 0, 0, 0 });
    bool sawTop = false;
    for (const std::uint32_t index : columnMesh.waterIndices) {
        const VoxelVertex& vertex = columnMesh.vertices[index];
        if (vertex.normal.y > 0.5f) {
            // The block below is full of water: the top stands in the upper block.
            assert(vertex.position.y <= 2.0f && vertex.position.y > 1.0f);
            sawTop = true;
        }
    }
    assert(sawTop);

    // A pool with air around it and sand under it. The surface sinks towards the open edge, so only the flat
    // middle merges (one rectangle for 4 x 4 cells); every cell along the edge and every cell of the walls
    // keeps its own slope. Where water meets the sand floor, only the sand face is drawn.
    VoxelWorld pool;
    for (int z = 0; z < 6; ++z) {
        for (int x = 0; x < 6; ++x) {
            pool.setBlock(x, 0, z, Blocks::Sand);
            pool.setBlock(x, 1, z, Blocks::Water);
        }
    }
    const auto poolMesh = GreedyMesher::build(pool, { 0, 0, 0 });
    {
        int surfaceQuads = 0;
        int wallQuads = 0;
        for (std::size_t i = 0; i < poolMesh.waterIndices.size(); i += 6) {
            if (poolMesh.vertices[poolMesh.waterIndices[i]].normal.y > 0.5f)
                ++surfaceQuads;
            else
                ++wallQuads;
        }
        assert(surfaceQuads == 1 + 20);
        assert(wallQuads == 4 * 6);
    }
    assert(!poolMesh.indices.empty() && poolMesh.indices.size() % 3 == 0);
    for (const std::uint32_t index : poolMesh.waterIndices)
        assert(poolMesh.vertices[index].textureTile == static_cast<std::uint32_t>(BlockTile::Water));
    for (const std::uint32_t index : poolMesh.indices)
        assert(poolMesh.vertices[index].textureTile != static_cast<std::uint32_t>(BlockTile::Water));

    // A lake held in by solid ground has a flat surface: the corners next to a wall do not sink. The surface
    // still has a unit quad along the shore, where the depth changes from corner to corner, and merges
    // everywhere else: 4 x 4 in the middle and 20 around; no wall is open.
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

    // Flowing water stands lower the less there is of it, and falling water fills its block.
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

    // The water surface knows how deep the water is below each corner: 0 where it touches the shore, the
    // full depth in the middle, and the cap on the walls so those still merge.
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
            // The top block is a source with air above it: 14/16 high, a little lower towards open edges.
            assert(vertex.position.y > 3.5f && vertex.position.y <= 3.0f + 14.0f / 16.0f);
            const bool shore =
                vertex.position.x == 0.0f || vertex.position.x == 3.0f || vertex.position.z == 0.0f || vertex.position.z == 3.0f;
            assert(vertex.waterDepth == (shore ? 0 : 3));
            ++surfaceVertices;
        } else {
            assert(vertex.waterDepth == kWaterDepthCap);
        }
    }
    assert(surfaceVertices > 0);

    // A bed under water is marked for the shader (caustics): 1 plus the blocks of water over it. The sand
    // under three blocks of water reads 4, and a dry face reads 0.
    int bedVertices = 0;
    for (const std::uint32_t index : basinMesh.indices) {
        const VoxelVertex& vertex = basinMesh.vertices[index];
        if (vertex.normal.y > 0.5f) {
            assert(vertex.waterDepth == 1 + 3);
            ++bedVertices;
        } else {
            // The sand's sides: the outer ones face air, the inner ones are hidden by the neighbouring sand.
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
                assert(vertex.waterDepth == 1 + kSubmergedCap);  // Deeper than the cap is as deep as the cap.
        }
    }

    // Edits on a chunk border invalidate an already-existing neighbouring mesh.
    VoxelWorld dirtyWorld;
    auto& dirtyLeft = dirtyWorld.ensureChunk({ 0, 0, 0 });
    auto& dirtyRight = dirtyWorld.ensureChunk({ 1, 0, 0 });
    dirtyLeft.clearDirty();
    dirtyRight.clearDirty();
    dirtyWorld.setBlock(ChunkSize - 1, 2, 2, Blocks::Stone);
    assert(dirtyLeft.dirtyMesh());
    assert(dirtyRight.dirtyMesh());

    // Corner AO reads diagonal chunks through the one-voxel snapshot halo.
    // Editing a voxel at an X/Z corner must invalidate the diagonal mesh too.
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

    // Three-axis chunk corners are dependencies too (not just X/Z edges).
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

    // Shared chunk borders are culled consistently from both chunk meshes.
    VoxelWorld seamWorld;
    seamWorld.setBlock(ChunkSize - 1, 0, 0, Blocks::Stone);
    seamWorld.setBlock(ChunkSize, 0, 0, Blocks::Stone);
    const auto left = GreedyMesher::build(seamWorld, { 0, 0, 0 });
    const auto right = GreedyMesher::build(seamWorld, { 1, 0, 0 });
    assert(left.indices.size() == 30);
    assert(right.indices.size() == 30);

    // A chunk never emits the faces of blocks that its neighbour owns.
    VoxelWorld borderWorld;
    borderWorld.setBlock(ChunkSize - 1, 0, 0, Blocks::Stone);
    borderWorld.ensureChunk({ 1, 0, 0 });
    assert(GreedyMesher::build(borderWorld, { 0, 0, 0 }).indices.size() == 36);
    assert(GreedyMesher::build(borderWorld, { 1, 0, 0 }).empty());

    OverworldConfig config;
    config.seed = 123456u;

    // Terrain, caves, ores and trees do not depend on the order columns are generated in. The test
    // looks for a 2 x 2 block of columns with trees in it, since trees reach over column borders.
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
    assert(statsA.chunksCreated >= 4 * 5);  // Every column reaches from the bedrock to above the sea.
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
    // Generating a column again changes nothing.
    assert(generateColumn(generatedA, config, firstColumnX, firstColumnZ).chunksCreated == 0);
    const VoxelMeshData terrainChunk = GreedyMesher::build(generatedA, { firstColumnX, -1, firstColumnZ });
    assert(!terrainChunk.empty());

    const auto blueprint = makeCryptBlueprint();
    const std::size_t dungeonBlocks = buildDungeon(generatedA, blueprint, { 40, 24, 40 });
    assert(dungeonBlocks > 0);
    assert(blueprint.width() >= 10 && blueprint.depth() >= 10);
    assert(generatedA.getBlock(40, 24, 40) == blueprint.floorBlock);
    assert(generatedA.getBlock(40, 25, 40) == blueprint.wallBlock);

    // The production starter-world recipe combines the procedural overworld
    // and a handcrafted crypt, then remains meshable across its chunk seams.
    VoxelWorld starterWorld;
    const StarterWorldStats starterStats = buildStarterWorld(starterWorld);
    assert(starterStats.chunks >= 50);
    assert(starterStats.blocks > 0);
    assert(starterStats.cryptBlocksPlaced > 0);
    // The spawn is where the planner put it, on dry land.
    const StarterPlan plan = planStarterWorld();
    assert(starterStats.spawnX == plan.spawnX && starterStats.spawnZ == plan.spawnZ);
    assert(starterStats.cryptX == plan.cryptX && starterStats.cryptZ == plan.cryptZ);
    assert(starterStats.spawnGroundY > WorldMinY);
    assert(starterWorld.getBlock(starterStats.spawnX, starterStats.spawnGroundY + 1, starterStats.spawnZ) == Air);
    assert(starterWorld.getBlock(starterStats.spawnX, starterStats.spawnGroundY + 2, starterStats.spawnZ) == Air);

    // The full first-person collision footprint must be clear at spawn. A
    // higher adjacent terrain column used to overlap the player's feet and
    // block all horizontal movement while F3 still reported valid key input.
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
    // Crypt construction must not leave detached tree voxels where it removed
    // the trunk but retained an overhanging canopy.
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

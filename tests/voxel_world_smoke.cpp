// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockRegistry.hpp"
#include "engine/voxel/DungeonBuilder.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <cassert>
#include <cstdint>
#include <iostream>
#include <stdexcept>

using namespace Engine::Voxel;

int main()
{
    const BlockRegistry blocks = BlockRegistry::makeDefault();
    assert(blocks.find("grass") == BlockRegistry::Grass);
    assert(blocks.find("stone") == BlockRegistry::Stone);
    assert(blocks.get(Air).occludesFaces == false);
    BlockRegistry registrationTest;
    BlockDefinition reservedAirName{};
    reservedAirName.id = 1;
    reservedAirName.name = "air";
    assert(!registrationTest.registerBlock(reservedAirName));

    // Negative world coordinates map to the expected chunk and local voxel.
    assert(floorDiv(-1, ChunkSize) == -1);
    assert(floorMod(-1, ChunkSize) == ChunkSize - 1);
    VoxelWorld world;
    assert(world.setBlock(-1, 0, -1, BlockRegistry::Stone));
    assert(world.getBlock(-1, 0, -1) == BlockRegistry::Stone);
    assert(world.findChunk({ -1, 0, -1 }) != nullptr);

    // A solid single block emits six visible quads, not twelve hidden triangles.
    VoxelWorld oneBlock;
    oneBlock.setBlock(0, 0, 0, BlockRegistry::Stone);
    VoxelMeshData cube = GreedyMesher::build(oneBlock, { 0, 0, 0 }, blocks);
    assert(cube.vertices.size() == 24);
    assert(cube.indices.size() == 36);

    // Block faces carry a stable atlas tile independent of repeated UVs.
    VoxelWorld grassBlock;
    grassBlock.setBlock(0, 0, 0, BlockRegistry::Grass);
    const VoxelMeshData grassCube = GreedyMesher::build(grassBlock, { 0, 0, 0 }, blocks);
    bool sawGrassTop = false, sawGrassSide = false, sawGrassBottom = false;
    for (std::size_t face = 0; face < grassCube.vertices.size(); face += 4) {
        const VoxelVertex& v = grassCube.vertices[face];
        if (v.normal.y > 0.5f)
            sawGrassTop |= v.textureTile == static_cast<std::uint8_t>(BlockTextureTile::GrassTop);
        else if (v.normal.y < -0.5f)
            sawGrassBottom |= v.textureTile == static_cast<std::uint8_t>(BlockTextureTile::Dirt);
        else
            sawGrassSide |= v.textureTile == static_cast<std::uint8_t>(BlockTextureTile::GrassSide);
    }
    assert(sawGrassTop && sawGrassSide && sawGrassBottom);

    // Two adjacent cubes merge to the six faces of a cuboid.
    VoxelWorld twoBlocks;
    twoBlocks.setBlock(0, 0, 0, BlockRegistry::Stone);
    twoBlocks.setBlock(1, 0, 0, BlockRegistry::Stone);
    VoxelMeshData cuboid = GreedyMesher::build(twoBlocks, { 0, 0, 0 }, blocks);
    assert(cuboid.vertices.size() == 24);
    assert(cuboid.indices.size() == 36);

    // Identical transparent blocks also suppress their shared internal face.
    VoxelWorld waterPair;
    waterPair.setBlock(0, 0, 0, BlockRegistry::Water);
    waterPair.setBlock(1, 0, 0, BlockRegistry::Water);
    const auto waterMesh = GreedyMesher::build(waterPair, { 0, 0, 0 }, blocks);
    assert(waterMesh.vertices.size() == 24);
    assert(waterMesh.indices.size() == 36);

    // Edits on a chunk border invalidate an already-existing neighbouring mesh.
    VoxelWorld dirtyWorld;
    auto& dirtyLeft = dirtyWorld.ensureChunk({ 0, 0, 0 });
    auto& dirtyRight = dirtyWorld.ensureChunk({ 1, 0, 0 });
    dirtyLeft.clearDirty();
    dirtyRight.clearDirty();
    dirtyWorld.setBlock(ChunkSize - 1, 2, 2, BlockRegistry::Stone);
    assert(dirtyLeft.dirtyMesh());
    assert(dirtyRight.dirtyMesh());

    // Shared chunk borders are culled consistently from both chunk meshes.
    VoxelWorld seamWorld;
    seamWorld.setBlock(ChunkSize - 1, 0, 0, BlockRegistry::Stone);
    seamWorld.setBlock(ChunkSize, 0, 0, BlockRegistry::Stone);
    const auto left = GreedyMesher::build(seamWorld, { 0, 0, 0 }, blocks);
    const auto right = GreedyMesher::build(seamWorld, { 1, 0, 0 }, blocks);
    assert(left.indices.size() == 30);
    assert(right.indices.size() == 30);

    OverworldConfig config;
    config.seed = 123456u;
    config.minChunkX = -1;
    config.maxChunkX = 0;
    config.minChunkZ = -1;
    config.maxChunkZ = 0;
    config.generateTrees = true;

    // Invalid content registries fail before partially mutating the world.
    VoxelWorld invalidRegistryWorld;
    bool rejectedMissingTerrainBlocks = false;
    try {
        (void)WorldGenerator::generateOverworld(invalidRegistryWorld, registrationTest, config);
    } catch (const std::invalid_argument&) {
        rejectedMissingTerrainBlocks = true;
    }
    assert(rejectedMissingTerrainBlocks);
    assert(invalidRegistryWorld.chunkCount() == 0);

    VoxelWorld generatedA;
    VoxelWorld generatedB;
    const auto statsA = WorldGenerator::generateOverworld(generatedA, blocks, config);
    const auto statsB = WorldGenerator::generateOverworld(generatedB, blocks, config);
    assert(statsA.chunksCreated == 8);
    assert(generatedA.chunkCount() == generatedB.chunkCount());
    assert(generatedA.blockCount() == generatedB.blockCount());
    assert(statsA.blocksWritten == statsB.blocksWritten);
    assert(generatedA.blockCount() > 0);
    for (int z = -16; z < 16; ++z) {
        for (int x = -16; x < 16; ++x) {
            for (int y = 0; y < 24; ++y)
                assert(generatedA.getBlock(x, y, z) == generatedB.getBlock(x, y, z));
        }
    }
    const VoxelMeshData terrainChunk = GreedyMesher::build(generatedA, { -1, 0, -1 }, blocks);
    assert(!terrainChunk.empty());

    // Streaming chunks in a different order must produce the exact same
    // terrain and tree placements as the finite region generator.
    VoxelWorld streamedTrees;
    const Int3 generationOrder[] = { { 0, 0, 0 }, { -1, 0, 0 }, { 0, 0, -1 }, { -1, 0, -1 } };
    std::size_t streamedTreeCount = 0;
    for (const Int3 coordinate : generationOrder)
        streamedTreeCount += WorldGenerator::generateChunk(streamedTrees, blocks, config, coordinate).treesCreated;
    assert(streamedTreeCount == statsA.treesCreated);
    for (int z = -16; z < 16; ++z) {
        for (int x = -16; x < 16; ++x) {
            for (int y = 0; y < 32; ++y)
                assert(generatedA.getBlock(x, y, z) == streamedTrees.getBlock(x, y, z));
        }
    }

    const auto blueprint = DungeonBuilder::makeCryptBlueprint();
    const auto dungeon = DungeonBuilder::build(generatedA, blueprint, { 40, 24, 40 });
    assert(dungeon.blocksPlaced > 0);
    assert(dungeon.size.x >= 10 && dungeon.size.z >= 10);
    assert(generatedA.getBlock(40, 24, 40) == blueprint.floorBlock);
    assert(generatedA.getBlock(40, 25, 40) == blueprint.wallBlock);

    // The production starter-world recipe combines the procedural overworld
    // and a handcrafted crypt, then remains meshable across its chunk seams.
    VoxelWorld starterWorld;
    const StarterWorldStats starterStats = StarterWorldBuilder::build(starterWorld, blocks);
    assert(starterStats.chunks >= 50);
    assert(starterStats.blocks > 0);
    assert(starterStats.overworld.treesCreated > 0);
    assert(starterStats.crypt.blocksPlaced > 0);
    // Crypt construction must not leave detached tree voxels where it removed
    // the trunk but retained an overhanging canopy.
    constexpr int cryptOriginX = 24;
    constexpr int cryptOriginZ = 24;
    const auto cryptBlueprint = DungeonBuilder::makeCryptBlueprint();
    const int cryptWidth = static_cast<int>(cryptBlueprint.layout.front().size());
    const int cryptDepth = static_cast<int>(cryptBlueprint.layout.size());
    for (int z = cryptOriginZ - 2; z < cryptOriginZ + cryptDepth + 2; ++z) {
        for (int x = cryptOriginX - 2; x < cryptOriginX + cryptWidth + 2; ++x) {
            for (int y = starterStats.cryptFloorY; y < ChunkSize * 2; ++y) {
                const BlockId id = starterWorld.getBlock(x, y, z);
                if (id != BlockRegistry::Leaves && id != BlockRegistry::PineLeaves && id != BlockRegistry::AutumnLeaves &&
                    id != BlockRegistry::Wood)
                    continue;
                const bool hasTreeNeighbour = starterWorld.getBlock(x - 1, y, z) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x + 1, y, z) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x, y - 1, z) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x, y + 1, z) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x, y, z - 1) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x, y, z + 1) == BlockRegistry::Wood ||
                                              starterWorld.getBlock(x - 1, y, z) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x + 1, y, z) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x, y + 1, z) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x, y - 1, z) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x, y, z - 1) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x, y, z + 1) == BlockRegistry::Leaves ||
                                              starterWorld.getBlock(x - 1, y, z) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x + 1, y, z) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x, y - 1, z) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x, y + 1, z) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x, y, z - 1) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x, y, z + 1) == BlockRegistry::PineLeaves ||
                                              starterWorld.getBlock(x - 1, y, z) == BlockRegistry::AutumnLeaves ||
                                              starterWorld.getBlock(x + 1, y, z) == BlockRegistry::AutumnLeaves ||
                                              starterWorld.getBlock(x, y - 1, z) == BlockRegistry::AutumnLeaves ||
                                              starterWorld.getBlock(x, y + 1, z) == BlockRegistry::AutumnLeaves ||
                                              starterWorld.getBlock(x, y, z - 1) == BlockRegistry::AutumnLeaves ||
                                              starterWorld.getBlock(x, y, z + 1) == BlockRegistry::AutumnLeaves;
                assert(hasTreeNeighbour);
            }
        }
    }
    // The starter seed is expected to exercise the added climate variants.
    std::size_t snowBlocks = 0, pineLeaves = 0, autumnLeaves = 0;
    for (const Int3 coordinate : starterWorld.chunkCoordinates()) {
        const VoxelChunk* chunk = starterWorld.findChunk(coordinate);
        if (!chunk)
            continue;
        for (const BlockId id : chunk->data()) {
            snowBlocks += id == BlockRegistry::Snow;
            pineLeaves += id == BlockRegistry::PineLeaves;
            autumnLeaves += id == BlockRegistry::AutumnLeaves;
        }
    }
    assert(snowBlocks > 0 && pineLeaves > 0 && autumnLeaves > 0);
    std::size_t starterVertices = 0;
    std::size_t starterIndices = 0;
    for (const Int3 coordinate : starterWorld.chunkCoordinates()) {
        const VoxelMeshData chunkMesh = GreedyMesher::build(starterWorld, coordinate, blocks);
        starterVertices += chunkMesh.vertices.size();
        starterIndices += chunkMesh.indices.size();
        for (const std::uint32_t index : chunkMesh.indices)
            assert(index < chunkMesh.vertices.size());
    }
    assert(starterVertices > 0 && starterIndices > 0);

    std::cout << "Voxel world smoke passed: chunks=" << generatedA.chunkCount() << " blocks=" << generatedA.blockCount()
              << " cubeTriangles=" << cube.triangleCount() << " mergedCuboidTriangles=" << cuboid.triangleCount()
              << " terrainTriangles=" << terrainChunk.triangleCount() << " dungeonBlocks=" << dungeon.blocksPlaced
              << " starterWorldBlocks=" << starterStats.blocks << " starterWorldTriangles=" << starterIndices / 3 << '\n';
    return 0;
}

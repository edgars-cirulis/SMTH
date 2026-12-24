#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/GreedyMesher.hpp"
#include "engine/voxel/PackedVertex.hpp"
#include "engine/voxel/StarterWorld.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <array>
#include <cassert>
#include <iostream>
#include <map>

using namespace Engine::Voxel;

namespace {
void testBlocks()
{
    assert(isPlant(Blocks::ShortGrass) && isPlant(Blocks::Heather) && isPlant(Blocks::SugarCane));
    assert(!isPlant(Air) && !isPlant(Blocks::Stone) && !isPlant(Blocks::Leaves) && !isPlant(Blocks::AetherCrystalOre));
    for (BlockId id = Blocks::FirstPlant; id <= Blocks::LastPlant; ++id) {
        const BlockDefinition& block = blockDefinition(id);
        assert(isRegisteredBlock(id) && isPlant(id));
        assert(!block.solid && !block.occludesFaces && block.lightOpacity == 0 && !block.affectedByGravity);
        assert(static_cast<std::uint32_t>(block.top) >= kFirstPlantTile && static_cast<std::uint32_t>(block.top) <= kLastPlantTile);
        assert(!canSupportPlant(id));
        assert(isOpenCell(id));
    }
    assert(canSupportPlant(Blocks::Grass) && canSupportPlant(Blocks::Sand) && canSupportPlant(Blocks::Dirt));
    assert(!canSupportPlant(Air) && !canSupportPlant(Blocks::Water) && !canSupportPlant(Blocks::Leaves));
    assert(isOpenCell(Air) && !isOpenCell(Blocks::Stone) && !isOpenCell(Blocks::Water));
    for (BlockId id = Blocks::FirstPlant; id <= Blocks::LastPlant; ++id) {
        bool found = false;
        for (const BlockId creative : kCreativeBlocks)
            found = found || creative == id;
        assert(found);
    }
}

void testPlantMesh()
{
    VoxelWorld world;
    world.setBlock(5, 0, 5, Blocks::Grass);
    world.setBlock(5, 1, 5, Blocks::ShortGrass);
    const VoxelMeshData mesh = GreedyMesher::build(world, { 0, 0, 0 });

    const auto groupSize = [&](int group) {
        return mesh.groupStart[static_cast<std::size_t>(group) + 1] - mesh.groupStart[static_cast<std::size_t>(group)];
    };
    assert(groupSize(kPlantGroup) == 12);
    assert(groupSize(kCutoutGroup) == 0);
    for (int group = 0; group < kChunkFaces; ++group)
        assert(groupSize(group) == 6);
    assert(mesh.vertices.size() == 24 + 8);
    assert(mesh.waterIndices.empty());

    std::array<const VoxelVertex*, 2> first{};
    int planes = 0;
    for (std::uint32_t i = mesh.groupStart[kPlantGroup]; i < mesh.groupStart[kPlantGroup + 1]; i += 6) {
        const VoxelVertex* quad = &mesh.vertices[mesh.indices[i]];
        assert(quad->corner == 0);
        first[static_cast<std::size_t>(planes++)] = quad;
    }
    assert(planes == 2);
    assert(first[0]->normal.y == 1.0f && first[1]->normal.y == -1.0f);
    assert(first[0]->position.x == 5.0f && first[0]->position.y == 1.0f && first[0]->position.z == 5.0f);
    assert(first[1]->position.x == 6.0f && first[1]->position.y == 1.0f && first[1]->position.z == 5.0f);
    for (std::uint32_t i = mesh.groupStart[kPlantGroup]; i < mesh.groupStart[kPlantGroup + 1]; ++i) {
        const VoxelVertex& vertex = mesh.vertices[mesh.indices[i]];
        assert(vertex.textureTile == static_cast<std::uint32_t>(BlockTile::ShortGrass));
        assert(vertex.position.y == 1.0f || vertex.position.y == 2.0f);
        assert((vertex.corner >> 1) == (vertex.position.y == 2.0f ? 1 : 0));
        assert(vertex.ambientOcclusion == 1.0f);
        const VoxelVertex back = unpackVertex(packVertex(vertex));
        assert(back.position.x == vertex.position.x && back.position.z == vertex.position.z && back.normal.y == vertex.normal.y);
        assert(back.corner == vertex.corner && back.uv.x == vertex.uv.x && back.uv.y == vertex.uv.y);
    }

    world.setBlock(6, 1, 5, Blocks::Stone);
    const VoxelMeshData beside = GreedyMesher::build(world, { 0, 0, 0 });
    assert(beside.groupStart[kPlantGroup + 1] - beside.groupStart[kPlantGroup] == 12);
    assert(beside.groupStart[faceOf(0, -1) + 1] - beside.groupStart[faceOf(0, -1)] == 6 + 6);
}

std::size_t checkPlantsHaveGround(const VoxelWorld& world, int x0, int z0, int x1, int z1)
{
    std::size_t plants = 0;
    for (int z = z0; z < z1; ++z) {
        for (int x = x0; x < x1; ++x) {
            for (int y = 40; y < 180; ++y) {
                const BlockId id = world.getBlock(x, y, z);
                if (!isPlant(id))
                    continue;
                ++plants;
                const BlockId below = world.getBlock(x, y - 1, z);
                assert(canSupportPlant(below) || (id == Blocks::SugarCane && below == Blocks::SugarCane));
            }
        }
    }
    return plants;
}

void testStarterWorld()
{
    VoxelWorld world;
    const StarterWorldStats stats = buildStarterWorld(world);
    const BlockId ground = world.getBlock(stats.spawnX, stats.spawnGroundY, stats.spawnZ);
    assert(canSupportPlant(ground));
    for (int dz = -1; dz <= 1; ++dz)
        for (int dx = -1; dx <= 1; ++dx)
            for (int y = stats.spawnGroundY + 1; y <= stats.spawnGroundY + 3; ++y)
                assert(world.getBlock(stats.spawnX + dx, y, stats.spawnZ + dz) == Air);
    const std::size_t plants = checkPlantsHaveGround(world, stats.cryptX - 20, stats.cryptZ - 20, stats.cryptX + 60, stats.cryptZ + 60);
    assert(plants > 0);
    std::cout << "starter world: " << plants << " plants near the crypt, all with ground\n";
}

void testGeneration()
{
    OverworldConfig config;
    VoxelWorld with;
    VoxelWorld without;
    OverworldConfig bare = config;
    bare.generatePlants = false;
    std::size_t created = 0;
    constexpr int kRadius = 10;
    for (int cz = -kRadius; cz < kRadius; ++cz) {
        for (int cx = -kRadius; cx < kRadius; ++cx) {
            created += generateColumn(with, config, cx, cz).plantsCreated;
            assert(generateColumn(without, bare, cx, cz).plantsCreated == 0);
        }
    }
    assert(created > 1000);

    std::map<BlockId, std::size_t> kinds;
    std::size_t plants = 0;
    constexpr int kEdge = kRadius * ChunkSize;
    for (int z = -kEdge; z < kEdge; ++z) {
        for (int x = -kEdge; x < kEdge; ++x) {
            for (int y = 40; y < 180; ++y) {
                const BlockId id = with.getBlock(x, y, z);
                assert(!isPlant(without.getBlock(x, y, z)));
                if (!isPlant(id))
                    continue;
                ++plants;
                ++kinds[id];
                const BlockId below = with.getBlock(x, y - 1, z);
                assert(canSupportPlant(below) || (id == Blocks::SugarCane && below == Blocks::SugarCane));
                assert(!isWater(with.getBlock(x, y + 1, z)) || id == Blocks::SugarCane);
                if (id != Blocks::SugarCane)
                    assert(!isPlant(with.getBlock(x, y + 1, z)));
                assert(without.getBlock(x, y, z) == Air || id == Blocks::SugarCane);
            }
        }
    }
    assert(plants == created);
    assert(kinds.size() >= 8);
    assert(kinds[Blocks::ShortGrass] > kinds[Blocks::Poppy] && kinds[Blocks::ShortGrass] > kinds[Blocks::DeadBush]);
    std::cout << "plants: " << plants << " in " << (2 * kRadius) * (2 * kRadius) << " columns, " << kinds.size() << " kinds\n";
}

void testPlantsNeedGround()
{
    ChunkManager manager(1);
    const StarterWorldStats stats = manager.initializeStarterWorld();
    const int x = stats.spawnX;
    const int z = stats.spawnZ;
    const int ground = stats.spawnGroundY;
    assert(manager.getBlock(x, ground + 1, z) == Air || isPlant(manager.getBlock(x, ground + 1, z)));

    assert(manager.setBlock(x, ground + 1, z, Blocks::Dandelion) || manager.getBlock(x, ground + 1, z) == Blocks::Dandelion);
    assert(manager.getBlock(x, ground + 1, z) == Blocks::Dandelion);
    const std::size_t edits = manager.editCount();
    assert(manager.setBlock(x, ground, z, Air));
    assert(manager.getBlock(x, ground + 1, z) == Air);
    assert(manager.editCount() >= edits + 2);

    assert(manager.setBlock(x, ground, z, Blocks::Sand));
    assert(manager.setBlock(x, ground + 1, z, Blocks::SugarCane));
    assert(manager.setBlock(x, ground + 2, z, Blocks::SugarCane));
    assert(manager.setBlock(x, ground, z, Air));
    assert(manager.getBlock(x, ground + 1, z) == Air);
}
}

int main()
{
    testBlocks();
    testPlantMesh();
    testGeneration();
    testStarterWorld();
    testPlantsNeedGround();
    std::cout << "Plants smoke passed\n";
    return 0;
}

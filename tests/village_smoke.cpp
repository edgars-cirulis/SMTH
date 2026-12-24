#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockPlacement.hpp"
#include "engine/voxel/BlockShapes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/Ponds.hpp"
#include "engine/voxel/Village.hpp"
#include "engine/voxel/VoxelWorld.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>
#include <vector>

using namespace Engine::Voxel;

namespace {
bool isLeaf(BlockId id)
{
    return id == Blocks::Leaves || id == Blocks::PineLeaves || id == Blocks::AutumnLeaves || id == Blocks::CherryLeaves ||
           id == Blocks::DarkOakLeaves;
}

bool passable(BlockId id)
{
    return isOpenCell(id) || blockDefinition(id).shape == BlockShape::Ladder;
}

void generateArea(VoxelWorld& world, const OverworldConfig& config, int minX, int minZ, int maxX, int maxZ, bool reverse)
{
    std::vector<std::pair<int, int>> columns;
    for (int z = floorDiv(minZ, ChunkSize); z <= floorDiv(maxZ, ChunkSize); ++z)
        for (int x = floorDiv(minX, ChunkSize); x <= floorDiv(maxX, ChunkSize); ++x)
            columns.emplace_back(x, z);
    if (reverse)
        std::reverse(columns.begin(), columns.end());
    for (const auto& [x, z] : columns)
        generateColumn(world, config, x, z);
}

VillageRect areaOf(const VillagePlan& plan)
{
    return plan.claim.grown(ChunkSize);
}

void testHomeVillage()
{
    const OverworldConfig config;
    const TerrainModel& terrain = terrainModel(config);
    const std::shared_ptr<const VillagePlan> home = villagePlan(terrain, 0, 0);
    assert(home->exists);
    assert(std::abs(home->centerX) <= 40 && std::abs(home->centerZ) <= 40);
    assert(home->pieces.size() >= 8);
    assert(home->claim.minX >= home->centerX - kVillageMaxReach && home->claim.maxX <= home->centerX + kVillageMaxReach);
    assert(home->claim.minZ >= home->centerZ - kVillageMaxReach && home->claim.maxZ <= home->centerZ + kVillageMaxReach);

    const TerrainModel fresh(config.seed, config.seaLevel);
    const std::shared_ptr<const VillagePlan> again = villagePlan(fresh, 0, 0);
    assert(again->exists && again->pieces.size() == home->pieces.size() && again->roads.size() == home->roads.size());
    for (std::size_t i = 0; i < home->pieces.size(); ++i) {
        const VillagePiece& a = home->pieces[i];
        const VillagePiece& b = again->pieces[i];
        assert(a.kind == b.kind && a.facing == b.facing && a.anchorX == b.anchorX && a.anchorZ == b.anchorZ && a.groundY == b.groundY &&
               a.seed == b.seed);
    }
}

void testPlanRules()
{
    const OverworldConfig config;
    const TerrainModel& terrain = terrainModel(config);
    int villages = 0;
    for (int regionZ = -3; regionZ <= 3; ++regionZ) {
        for (int regionX = -3; regionX <= 3; ++regionX) {
            const std::shared_ptr<const VillagePlan> plan = villagePlan(terrain, regionX, regionZ);
            if (!plan->exists)
                continue;
            ++villages;
            int doorHouses = 0;
            for (std::size_t i = 0; i < plan->pieces.size(); ++i) {
                const VillagePiece& piece = plan->pieces[i];
                assert(piece.groundY >= config.seaLevel + 1);
                assert(plan->claim.overlaps(piece.footprint));
                if (piece.kind == PieceKind::Lamp)
                    continue;
                if (piece.kind != PieceKind::Well && piece.kind != PieceKind::Garden && piece.kind != PieceKind::Stall)
                    ++doorHouses;
                assert(!piece.footprint.overlaps(plan->plaza.grown(0)) || piece.kind == PieceKind::Well);
                for (const VillageRect& road : plan->roads)
                    assert(!piece.footprint.grown(1).overlaps(road) || piece.kind == PieceKind::Well);
                for (std::size_t j = i + 1; j < plan->pieces.size(); ++j) {
                    if (plan->pieces[j].kind == PieceKind::Lamp)
                        continue;
                    assert(!piece.footprint.grown(1).overlaps(plan->pieces[j].footprint.grown(1)) || piece.kind == PieceKind::Well ||
                           plan->pieces[j].kind == PieceKind::Well);
                }
            }
            assert(doorHouses >= 4);
            assert(insideVillage(terrain, plan->centerX, plan->centerZ, 0));
        }
    }
    assert(villages >= 3);

    const SpawnSite spawn = findSpawnSite(config);
    assert(!insideVillage(terrain, spawn.x, spawn.z, kVillageSpawnMargin));
}

void testGenerationIsOrderIndependent()
{
    const OverworldConfig config;
    const TerrainModel& terrain = terrainModel(config);
    const std::shared_ptr<const VillagePlan> plan = villagePlan(terrain, 0, 0);
    assert(plan->exists);
    const VillageRect area = areaOf(*plan);

    VoxelWorld forward;
    VoxelWorld backward;
    generateArea(forward, config, area.minX, area.minZ, area.maxX, area.maxZ, false);
    generateArea(backward, config, area.minX, area.minZ, area.maxX, area.maxZ, true);
    std::size_t solid = 0;
    for (int z = plan->claim.minZ; z <= plan->claim.maxZ; ++z) {
        for (int x = plan->claim.minX; x <= plan->claim.maxX; ++x) {
            for (int y = config.seaLevel - 8; y < config.seaLevel + 60; ++y) {
                const BlockId a = forward.getBlock(x, y, z);
                assert(a == backward.getBlock(x, y, z));
                solid += a != Air ? 1 : 0;
            }
        }
    }
    assert(solid > 1000);

    OverworldConfig empty = config;
    empty.generateVillages = false;
    VoxelWorld bare;
    generateArea(bare, empty, area.minX, area.minZ, area.maxX, area.maxZ, false);
    std::size_t differing = 0;
    for (int z = plan->plaza.minZ; z <= plan->plaza.maxZ; ++z)
        for (int x = plan->plaza.minX; x <= plan->plaza.maxX; ++x)
            for (int y = plan->groundY - 3; y < plan->groundY + 6; ++y)
                differing += forward.getBlock(x, y, z) != bare.getBlock(x, y, z) ? 1 : 0;
    assert(differing > 40);
}

void testStructures()
{
    const OverworldConfig config;
    const TerrainModel& terrain = terrainModel(config);
    const std::shared_ptr<const VillagePlan> plan = villagePlan(terrain, 0, 0);
    VoxelWorld world;
    const VillageRect area = areaOf(*plan);
    generateArea(world, config, area.minX, area.minZ, area.maxX, area.maxZ, false);
    const auto get = [&](int x, int y, int z) { return world.getBlock(x, y, z); };

    std::size_t doors = 0;
    std::size_t torches = 0;
    std::size_t ladders = 0;
    std::size_t panes = 0;
    std::size_t stairs = 0;
    for (int z = plan->claim.minZ; z <= plan->claim.maxZ; ++z) {
        for (int x = plan->claim.minX; x <= plan->claim.maxX; ++x) {
            for (int y = plan->groundY - 4; y < plan->groundY + 30; ++y) {
                const BlockId id = get(x, y, z);
                assert(!isLeaf(id));
                const BlockShape shape = blockDefinition(id).shape;
                if (shape == BlockShape::Door || shape == BlockShape::Ladder || shape == BlockShape::Torch) {
                    assert(!lostSupport({ x, y, z }, get));
                    doors += shape == BlockShape::Door ? 1 : 0;
                    torches += shape == BlockShape::Torch ? 1 : 0;
                    ladders += shape == BlockShape::Ladder ? 1 : 0;
                }
                panes += id == Blocks::GlassPane ? 1 : 0;
                stairs += shape == BlockShape::Stairs ? 1 : 0;
                assert(!isWater(id) || y <= plan->groundY + 2);
            }
        }
    }
    assert(doors >= 8);
    assert(torches >= 8);
    assert(panes >= 8);
    assert(stairs >= 40);
    assert(ladders >= 1);

    for (const VillagePiece& piece : plan->pieces) {
        if (piece.kind == PieceKind::Lamp || piece.kind == PieceKind::Well)
            continue;
        for (int z = piece.footprint.minZ; z <= piece.footprint.maxZ; ++z) {
            for (int x = piece.footprint.minX; x <= piece.footprint.maxX; ++x) {
                assert(get(x, piece.groundY, z) != Air);
                assert(get(x, piece.groundY - 1, z) != Air);
                assert(!isPlant(get(x, piece.groundY + 1, z)) || piece.kind == PieceKind::Garden);
            }
        }
        if (piece.kind == PieceKind::Garden || piece.kind == PieceKind::Stall)
            continue;
        const int doorU = (piece.width - 1) / 2;
        const int rightX = kFacingX[(piece.facing + 1) & 3];
        const int rightZ = kFacingZ[(piece.facing + 1) & 3];
        const int doorX = piece.anchorX + doorU * rightX;
        const int doorZ = piece.anchorZ + doorU * rightZ;
        const BlockDefinition& lower = blockDefinition(get(doorX, piece.groundY + 1, doorZ));
        const BlockDefinition& upper = blockDefinition(get(doorX, piece.groundY + 2, doorZ));
        assert(lower.shape == BlockShape::Door && upper.shape == BlockShape::Door);
        assert(!doorUpper(lower) && doorUpper(upper));
        assert(doorFacing(lower) == ((piece.facing + 2) & 3));
        const int outsideX = doorX + kFacingX[piece.facing];
        const int outsideZ = doorZ + kFacingZ[piece.facing];
        assert(isOpenCell(get(outsideX, piece.groundY + 1, outsideZ)) ||
               blockDefinition(get(outsideX, piece.groundY + 1, outsideZ)).shape == BlockShape::Torch);
        assert(isOpenCell(get(outsideX, piece.groundY + 2, outsideZ)));
        const int insideX = doorX - kFacingX[piece.facing];
        const int insideZ = doorZ - kFacingZ[piece.facing];
        assert(passable(get(insideX, piece.groundY + 1, insideZ)));
        assert(passable(get(insideX, piece.groundY + 2, insideZ)));
    }

    for (const VillageRect& road : plan->roads) {
        std::size_t paved = 0;
        std::size_t tiles = 0;
        for (int z = road.minZ; z <= road.maxZ; ++z) {
            for (int x = road.minX; x <= road.maxX; ++x) {
                ++tiles;
                for (int y = plan->groundY + 12; y > plan->groundY - 14; --y) {
                    const BlockId id = get(x, y, z);
                    if (id == Air || isPlant(id))
                        continue;
                    paved += (id == Blocks::Gravel || id == Blocks::CoarseDirt || id == Blocks::Cobblestone || id == Blocks::Dirt ||
                              id == Blocks::Sand || id == Blocks::Sandstone)
                                 ? 1
                                 : 0;
                    break;
                }
            }
        }
        assert(paved * 10 >= tiles * 8);
    }
}

void testPonds()
{
    const OverworldConfig config;
    const TerrainModel& terrain = terrainModel(config);
    int checked = 0;
    for (int cellZ = -4; cellZ <= 4 && checked < 4; ++cellZ) {
        for (int cellX = -4; cellX <= 4 && checked < 4; ++cellX) {
            const Pond pond = pondInCell(terrain, cellX, cellZ);
            if (!pond.exists)
                continue;
            ++checked;
            VoxelWorld world;
            generateArea(world, config, pond.centerX - 16, pond.centerZ - 16, pond.centerX + 16, pond.centerZ + 16, false);
            const auto get = [&](int x, int y, int z) { return world.getBlock(x, y, z); };
            assert(isWater(get(pond.centerX, pond.waterY, pond.centerZ)) || get(pond.centerX, pond.waterY, pond.centerZ) == Blocks::Ice);
            assert(get(pond.centerX, pond.waterY + 1, pond.centerZ) == Air || isPlant(get(pond.centerX, pond.waterY + 1, pond.centerZ)));
            assert(!isWater(get(pond.centerX, pond.waterY - 4, pond.centerZ)));
            std::size_t water = 0;
            for (int z = pond.centerZ - 12; z <= pond.centerZ + 12; ++z) {
                for (int x = pond.centerX - 12; x <= pond.centerX + 12; ++x) {
                    if (!isWater(get(x, pond.waterY, z)))
                        continue;
                    ++water;
                    for (int d = 0; d < 4; ++d) {
                        const BlockId side = get(x + kFacingX[d], pond.waterY, z + kFacingZ[d]);
                        assert(isWater(side) || side == Blocks::Ice || blockDefinition(side).solid);
                    }
                }
            }
            assert(water >= 12);
            for (int z = pond.centerZ - pond.radiusZ; z <= pond.centerZ + pond.radiusZ; ++z)
                for (int x = pond.centerX - pond.radiusX; x <= pond.centerX + pond.radiusX; ++x)
                    for (int y = pond.waterY - 3; y < pond.waterY + 20; ++y)
                        assert(!isLeaf(get(x, y, z)));
            assert(nearPond(terrain, pond.centerX, pond.centerZ, 0));
        }
    }
    assert(checked >= 2);
}
}

int main()
{
    testHomeVillage();
    testPlanRules();
    testGenerationIsOrderIndependent();
    testStructures();
    testPonds();
    std::cout << "village_smoke passed\n";
    return 0;
}

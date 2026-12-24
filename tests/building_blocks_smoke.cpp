#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/BlockPlacement.hpp"
#include "engine/voxel/BlockShapes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/PackedVertex.hpp"
#include "engine/voxel/PrecipitationCeiling.hpp"
#include "engine/voxel/Raycast.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>
#include <numbers>
#include <span>

using namespace Engine::Voxel;

namespace {
struct Grid {
    std::map<std::array<int, 3>, BlockId> cells;

    void set(int x, int y, int z, BlockId id) { cells[{ x, y, z }] = id; }
    BlockId operator()(int x, int y, int z) const
    {
        const auto found = cells.find({ x, y, z });
        if (found != cells.end())
            return found->second;
        return y < 0 ? Blocks::Stone : Air;
    }
};

int volume(const BoxList& boxes)
{
    int total = 0;
    for (const Box& box : boxes)
        total += (box.x1 - box.x0) * (box.y1 - box.y0) * (box.z1 - box.z0);
    return total;
}

bool hasBox(const BoxList& boxes, const Box& wanted)
{
    return std::any_of(boxes.begin(), boxes.end(), [&](const Box& box) { return box == wanted; });
}

bool contains(const std::vector<Int3>& cells, Int3 cell)
{
    return std::find(cells.begin(), cells.end(), cell) != cells.end();
}

void testRegistry()
{
    assert(Blocks::LastBlock >= 600);
    for (BlockId id = 0; id <= Blocks::LastBlock; ++id) {
        const BlockDefinition& definition = blockDefinition(id);
        assert(isRegisteredBlock(id));
        const BlockId item = itemOf(id);
        assert(isRegisteredBlock(item) && itemOf(item) == item);
        assert(blockDefinition(item).shape == definition.shape);
        if (!isShaped(id))
            continue;
        assert(withState(item, definition.state) == id);
        const BoxList visual = shapeBoxes(id, BoxKind::Visual);
        assert(!visual.empty());
        for (const Box& box : visual)
            assert(box.x0 < box.x1 && box.y0 < box.y1 && box.z0 < box.z1 && box.x1 <= 16 && box.z1 <= 16 && box.y1 <= 16);
        for (const BoxKind kind : { BoxKind::Collision, BoxKind::Selection })
            assert(shapeBoxes(id, kind).count <= kMaxBoxes);
    }
    assert(!isRegisteredBlock(static_cast<BlockId>(Blocks::LastBlock + 1)));
    assert(!blockDefinition(Blocks::Ladder).solid && !blockDefinition(Blocks::Torch).solid);
    assert(blockDefinition(Blocks::Torch).lightEmission > 0);
    assert(isClimbable(Blocks::Ladder) && !isClimbable(Blocks::OakFence));
    assert(isSturdy(Blocks::Stone) && !isSturdy(Blocks::FirstSlab) && !isSturdy(Blocks::Glass) && !isSturdy(Blocks::OakFence));
}

void testShapes()
{
    const BlockId bottom = Blocks::FirstSlab;
    const BlockId top = withState(Blocks::FirstSlab, 1);
    assert(shapeBoxes(bottom, BoxKind::Collision).count == 1 && hasBox(shapeBoxes(bottom, BoxKind::Collision), { 0, 0, 0, 16, 8, 16 }));
    assert(hasBox(shapeBoxes(top, BoxKind::Collision), { 0, 8, 0, 16, 16, 16 }));

    const BlockId stairs = withState(Blocks::FirstStairs, makeStairState(North, 0));
    const BoxList straight = shapeBoxes(stairs, BoxKind::Collision);
    assert(volume(straight) == 16 * 16 * 8 + 16 * 8 * 8);
    assert(hasBox(straight, { 0, 8, 0, 16, 16, 8 }));
    const BlockId upsideDown = withState(Blocks::FirstStairs, makeStairState(North, 1));
    assert(volume(shapeBoxes(upsideDown, BoxKind::Collision)) == volume(straight));
    assert(hasBox(shapeBoxes(upsideDown, BoxKind::Collision), { 0, 0, 0, 16, 8, 8 }));

    const BlockId stairsEast = withState(Blocks::FirstStairs, makeStairState(East, 0));
    const auto cornerNeighbors = [&](int dx, int dy, int dz) { return dx == 1 && dy == 0 && dz == 0 ? stairs : Air; };
    const BoxList outer = shapeBoxes(stairsEast, BoxKind::Collision, cornerNeighbors);
    assert(volume(outer) == 16 * 16 * 8 + 8 * 8 * 8);
    const auto innerNeighbors = [&](int dx, int dy, int dz) { return dx == -1 && dy == 0 && dz == 0 ? stairs : Air; };
    const BoxList inner = shapeBoxes(stairsEast, BoxKind::Collision, innerNeighbors);
    assert(volume(inner) == 16 * 16 * 8 + 16 * 8 * 8 + 8 * 8 * 8);

    const BoxList lonePost = shapeBoxes(Blocks::OakFence, BoxKind::Collision);
    assert(lonePost.count == 1 && hasBox(lonePost, { 6, 0, 6, 10, 24, 10 }));
    const auto fenceEast = [](int dx, int dy, int dz) { return dx == 1 && dy == 0 && dz == 0 ? Blocks::Stone : Air; };
    const BoxList joined = shapeBoxes(Blocks::OakFence, BoxKind::Collision, fenceEast);
    assert(joined.count == 2 && hasBox(joined, { 10, 0, 7, 16, 24, 9 }));
    assert(shapeBoxes(Blocks::OakFence, BoxKind::Visual, fenceEast).count == 3);

    const BlockId closedGate = withState(Blocks::OakGate, makeGateState(North, false));
    const BlockId openGate = withState(Blocks::OakGate, makeGateState(North, true));
    assert(shapeBoxes(closedGate, BoxKind::Collision).count == 1 && shapeBoxes(openGate, BoxKind::Collision).empty());
    assert(!shapeBoxes(openGate, BoxKind::Selection).empty());

    const BlockId closedDoor = withState(Blocks::OakDoor, makeDoorState(North, false, false, false));
    const BlockId openDoor = withState(Blocks::OakDoor, makeDoorState(North, false, true, false));
    assert(hasBox(shapeBoxes(closedDoor, BoxKind::Collision), { 0, 0, 13, 16, 16, 16 }));
    const BoxList swung = shapeBoxes(openDoor, BoxKind::Collision);
    assert(swung.count == 1 && swung.items[0] != shapeBoxes(closedDoor, BoxKind::Collision).items[0]);

    const BlockId ladder = withState(Blocks::Ladder, East);
    assert(hasBox(shapeBoxes(ladder, BoxKind::Selection), { 0, 0, 0, 3, 16, 16 }));
    assert(shapeBoxes(Blocks::Torch, BoxKind::Collision).empty() && !shapeBoxes(Blocks::Torch, BoxKind::Selection).empty());
    assert(shapeBoxes(Air, BoxKind::Selection).empty() && shapeBoxes(Blocks::Water, BoxKind::Selection).empty());
    assert(shapeBoxes(Blocks::Stone, BoxKind::Collision).count == 1);
}

PlacementRequest request(BlockId item, Int3 target, Int3 normal, std::array<double, 3> point, float yaw = 0.0f)
{
    return { item, target, normal, point, yaw };
}

void testFacing()
{
    assert(facingFromYaw(0.0f) == East);
    assert(facingFromYaw(std::numbers::pi_v<float> * 0.5f) == South);
    assert(facingFromYaw(std::numbers::pi_v<float>) == West);
    assert(facingFromYaw(-std::numbers::pi_v<float> * 0.5f) == North);
    assert(facingFromNormal({ 0, 0, -1 }) == North && facingFromNormal({ -1, 0, 0 }) == West);
    assert(!facingFromNormal({ 0, 1, 0 }));
}

void testPlacement()
{
    Grid grid;
    const Int3 floor{ 0, -1, 0 };
    const Int3 up{ 0, 1, 0 };

    const auto cube = planPlacement(request(Blocks::Brick, floor, up, { 0.5, 0.0, 0.5 }), grid);
    assert(cube && cube->count == 1 && cube->blocks[0].cell == (Int3{ 0, 0, 0 }) && cube->blocks[0].id == Blocks::Brick);
    assert(!planPlacement(request(Blocks::Brick, floor, {}, { 0.5, 0.0, 0.5 }), grid));

    const auto lowSlab = planPlacement(request(Blocks::FirstSlab, { 0, 0, 0 }, { 1, 0, 0 }, { 1.0, 0.3, 0.5 }), grid);
    assert(lowSlab && lowSlab->blocks[0].id == withState(Blocks::FirstSlab, 0));
    const auto highSlab = planPlacement(request(Blocks::FirstSlab, { 0, 0, 0 }, { 1, 0, 0 }, { 1.0, 0.8, 0.5 }), grid);
    assert(highSlab && highSlab->blocks[0].id == withState(Blocks::FirstSlab, 1));
    const auto ceilingSlab = planPlacement(request(Blocks::FirstSlab, { 0, 3, 0 }, { 0, -1, 0 }, { 0.5, 3.0, 0.5 }), grid);
    assert(ceilingSlab && ceilingSlab->blocks[0].id == withState(Blocks::FirstSlab, 1));

    grid.set(0, 0, 0, withState(Blocks::FirstSlab, 0));
    const auto merged = planPlacement(request(Blocks::FirstSlab, { 0, 0, 0 }, up, { 0.5, 0.5, 0.5 }), grid);
    assert(merged && merged->count == 1 && merged->blocks[0].cell == (Int3{ 0, 0, 0 }));
    assert(merged->blocks[0].id == blockDefinition(Blocks::FirstSlab).full);
    const auto sideOfSlab = planPlacement(request(Blocks::FirstSlab, { 0, 0, 0 }, { 1, 0, 0 }, { 1.0, 0.25, 0.5 }), grid);
    assert(sideOfSlab && sideOfSlab->blocks[0].cell == (Int3{ 1, 0, 0 }));
    grid.cells.clear();

    const auto stairs = planPlacement(request(Blocks::FirstStairs, floor, up, { 0.5, 0.0, 0.5 }, -std::numbers::pi_v<float> * 0.5f), grid);
    assert(stairs && stairs->blocks[0].id == withState(Blocks::FirstStairs, makeStairState(North, 0)));
    const auto hanging = planPlacement(request(Blocks::FirstStairs, { 0, 3, 0 }, { 0, -1, 0 }, { 0.5, 3.0, 0.5 }, 0.0f), grid);
    assert(hanging && hanging->blocks[0].id == withState(Blocks::FirstStairs, makeStairState(East, 1)));

    const auto door = planPlacement(request(Blocks::OakDoor, floor, up, { 0.5, 0.0, 0.2 }, 0.0f), grid);
    assert(door && door->count == 2);
    assert(door->blocks[0].cell == (Int3{ 0, 0, 0 }) && door->blocks[1].cell == (Int3{ 0, 1, 0 }));
    assert(!doorUpper(blockDefinition(door->blocks[0].id)) && doorUpper(blockDefinition(door->blocks[1].id)));
    assert(doorFacing(blockDefinition(door->blocks[0].id)) == East);
    const auto mirrored = planPlacement(request(Blocks::OakDoor, floor, up, { 0.5, 0.0, 0.8 }, 0.0f), grid);
    assert(mirrored && doorHingeRight(blockDefinition(door->blocks[0].id)) != doorHingeRight(blockDefinition(mirrored->blocks[0].id)));
    grid.set(0, 1, 0, Blocks::Stone);
    assert(!planPlacement(request(Blocks::OakDoor, floor, up, { 0.5, 0.0, 0.5 }), grid));
    grid.cells.clear();
    assert(!planPlacement(request(Blocks::OakDoor, { 5, 4, 5 }, up, { 5.5, 5.0, 5.5 }), grid));

    const Int3 wall{ 1, 0, 0 };
    grid.set(1, 0, 0, Blocks::Stone);
    const auto ladder = planPlacement(request(Blocks::Ladder, wall, { -1, 0, 0 }, { 1.0, 0.5, 0.5 }), grid);
    assert(ladder && ladder->blocks[0].cell == (Int3{ 0, 0, 0 }));
    assert(blockDefinition(ladder->blocks[0].id).state == West && isClimbable(ladder->blocks[0].id));
    assert(!planPlacement(request(Blocks::Ladder, floor, up, { 0.5, 0.0, 0.5 }), grid));
    grid.set(1, 0, 0, Blocks::Glass);
    assert(!planPlacement(request(Blocks::Ladder, wall, { -1, 0, 0 }, { 1.0, 0.5, 0.5 }), grid));
    grid.set(1, 0, 0, withState(Blocks::FirstSlab, 0));
    assert(!planPlacement(request(Blocks::Ladder, wall, { -1, 0, 0 }, { 1.0, 0.25, 0.5 }), grid));

    grid.set(1, 0, 0, Blocks::Stone);
    const auto floorTorch = planPlacement(request(Blocks::Torch, floor, up, { 0.5, 0.0, 0.5 }), grid);
    assert(floorTorch && blockDefinition(floorTorch->blocks[0].id).state == 0);
    const auto wallTorch = planPlacement(request(Blocks::Torch, wall, { -1, 0, 0 }, { 1.0, 0.5, 0.5 }), grid);
    assert(wallTorch && blockDefinition(wallTorch->blocks[0].id).state == 1 + West);
    assert(!planPlacement(request(Blocks::Torch, wall, { 0, -1, 0 }, { 1.5, 0.0, 0.5 }), grid));
    grid.set(0, 0, 0, Blocks::OakFence);
    assert(!planPlacement(request(Blocks::Torch, { 0, 0, 0 }, up, { 0.5, 1.0, 0.5 }), grid));
    grid.set(0, 0, 0, withState(Blocks::FirstSlab, 0));
    assert(!planPlacement(request(Blocks::Torch, { 0, 0, 0 }, up, { 0.5, 0.5, 0.5 }), grid));
    grid.set(0, 0, 0, withState(Blocks::FirstSlab, 1));
    assert(planPlacement(request(Blocks::Torch, { 0, 0, 0 }, up, { 0.5, 1.0, 0.5 }), grid));
    grid.cells.clear();

    grid.set(0, 0, 0, Blocks::ShortGrass);
    const auto replaced = planPlacement(request(Blocks::Brick, { 0, 0, 0 }, up, { 0.5, 0.3, 0.5 }), grid);
    assert(replaced && replaced->blocks[0].cell == (Int3{ 0, 0, 0 }));
    grid.cells.clear();
    grid.set(0, -1, 0, withState(Blocks::FirstSlab, 1));
    assert(!planPlacement(request(Blocks::ShortGrass, floor, up, { 0.5, 0.0, 0.5 }), grid));
    grid.set(0, -1, 0, Blocks::Dirt);
    assert(planPlacement(request(Blocks::ShortGrass, floor, up, { 0.5, 0.0, 0.5 }), grid));

    assert(isInteractive(Blocks::OakDoor) && isInteractive(Blocks::OakGate) && !isInteractive(Blocks::Stone));
}

void testToggle()
{
    Grid grid;
    const Int3 origin{ 0, 0, 0 };
    grid.set(0, 0, 0, withState(Blocks::OakDoor, makeDoorState(South, true, false, false)));
    grid.set(0, 1, 0, withState(Blocks::OakDoor, makeDoorState(South, true, false, true)));
    const std::vector<PlacedBlock> opened = toggleInteractive(origin, grid);
    assert(opened.size() == 2);
    for (const PlacedBlock& block : opened) {
        assert(doorOpen(blockDefinition(block.id)));
        grid.set(block.cell.x, block.cell.y, block.cell.z, block.id);
    }
    assert(doorUpper(blockDefinition(grid(0, 1, 0))) && doorHingeRight(blockDefinition(grid(0, 0, 0))));
    const std::vector<PlacedBlock> closed = toggleInteractive({ 0, 1, 0 }, grid);
    assert(closed.size() == 2);
    for (const PlacedBlock& block : closed)
        assert(!doorOpen(blockDefinition(block.id)));

    grid.set(4, 0, 4, withState(Blocks::OakGate, makeGateState(East, false)));
    const std::vector<PlacedBlock> gate = toggleInteractive({ 4, 0, 4 }, grid);
    assert(gate.size() == 1 && gateOpen(blockDefinition(gate[0].id)) && gateFacing(blockDefinition(gate[0].id)) == East);
    assert(toggleInteractive({ 9, 0, 9 }, grid).empty());
}

void testSupportCascade()
{
    Grid grid;
    grid.set(0, 0, 0, Blocks::Torch);
    grid.set(3, 0, 0, withState(Blocks::OakDoor, makeDoorState(North, false, false, false)));
    grid.set(3, 1, 0, withState(Blocks::OakDoor, makeDoorState(North, false, false, true)));
    for (int y = 0; y < 4; ++y)
        grid.set(6, y, 0, withState(Blocks::Ladder, West));
    for (int y = 0; y < 4; ++y)
        grid.set(7, y, 0, Blocks::Stone);
    grid.set(10, 0, 0, withState(Blocks::Torch, static_cast<std::uint8_t>(1 + East)));
    grid.set(9, 0, 0, Blocks::Stone);

    const std::vector<Int3> torch = unsupportedAround({ 0, -1, 0 }, grid, { { 0, -1, 0 } });
    assert(torch.size() == 1 && torch[0] == (Int3{ 0, 0, 0 }));

    const std::vector<Int3> door = unsupportedAround({ 3, -1, 0 }, grid, { { 3, -1, 0 } });
    assert(door.size() == 2 && contains(door, { 3, 0, 0 }) && contains(door, { 3, 1, 0 }));
    const std::vector<Int3> upperOnly = unsupportedAround({ 3, 1, 0 }, grid, { { 3, 1, 0 } });
    assert(upperOnly.size() == 1 && upperOnly[0] == (Int3{ 3, 0, 0 }));

    const std::vector<Int3> ladder = unsupportedAround({ 7, 1, 0 }, grid, { { 7, 1, 0 } });
    assert(ladder.size() == 1 && ladder[0] == (Int3{ 6, 1, 0 }));

    const std::vector<Int3> wallTorch = unsupportedAround({ 9, 0, 0 }, grid, { { 9, 0, 0 } });
    assert(wallTorch.size() == 1 && wallTorch[0] == (Int3{ 10, 0, 0 }));

    assert(unsupportedAround({ 20, 0, 20 }, grid, {}).empty());
}

void testRaycastBoxes()
{
    const auto boxesAt = [](int x, int y, int z) {
        BoxList list;
        if (x == 2 && y == 0 && z == 0)
            list.add(0, 0, 0, 16, 8, 16);
        if (x == 5 && y == 0 && z == 0)
            list.add(6, 0, 6, 10, 16, 10);
        return list;
    };
    const auto over = raycastBoxes({ 0.5, 0.75, 0.5 }, { 1.0, 0.0, 0.0 }, 3.0, boxesAt);
    assert(!over);
    const auto side = raycastBoxes({ 0.5, 0.25, 0.5 }, { 1.0, 0.0, 0.0 }, 4.0, boxesAt);
    assert(side && side->block == (Int3{ 2, 0, 0 }) && side->normal == (Int3{ -1, 0, 0 }) && std::abs(side->point[0] - 2.0) < 1e-9);
    const auto top = raycastBoxes({ 2.5, 3.0, 0.5 }, { 0.0, -1.0, 0.0 }, 6.0, boxesAt);
    assert(top && top->block == (Int3{ 2, 0, 0 }) && top->normal == (Int3{ 0, 1, 0 }) && std::abs(top->point[1] - 0.5) < 1e-9);
    const auto missPost = raycastBoxes({ 4.5, 0.5, 0.1 }, { 1.0, 0.0, 0.0 }, 4.0, boxesAt);
    assert(!missPost);
    const auto hitPost = raycastBoxes({ 4.5, 0.5, 0.5 }, { 1.0, 0.0, 0.0 }, 4.0, boxesAt);
    assert(hitPost && hitPost->block == (Int3{ 5, 0, 0 }) && std::abs(hitPost->point[0] - 5.375) < 1e-9);
    const auto nothing = raycastBoxes({ 0.5, 0.5, 0.5 }, { 0.0, 1.0, 0.0 }, 10.0, boxesAt);
    assert(!nothing);
}

struct Site {
    int x = 0;
    int z = 0;
    static constexpr int y = 200;
};

Site prepareSite(ChunkManager& manager)
{
    const StarterWorldStats stats = manager.initializeStarterWorld();
    Site site;
    site.x = floorDiv(stats.spawnX, ChunkSize) * ChunkSize + 3;
    site.z = floorDiv(stats.spawnZ, ChunkSize) * ChunkSize + 3;
    for (int dz = 0; dz < 10; ++dz)
        for (int dx = 0; dx < 10; ++dx)
            assert(manager.setBlock(site.x + dx, Site::y - 1, site.z + dz, Blocks::Stone));
    return site;
}

bool place(ChunkManager& manager, BlockId item, Int3 target, Int3 normal, std::array<double, 3> point, float yaw = 0.0f)
{
    const auto get = [&](int x, int y, int z) { return manager.getBlock(x, y, z); };
    const std::optional<PlacementResult> plan = planPlacement(request(item, target, normal, point, yaw), get);
    if (!plan)
        return false;
    return manager.setBlocks(std::span<const PlacedBlock>(plan->blocks.data(), static_cast<std::size_t>(plan->count)));
}

void testWorldEditing()
{
    ChunkManager manager(1);
    const Site site = prepareSite(manager);
    const int x = site.x;
    const int y = Site::y;
    const int z = site.z;

    assert(place(manager, Blocks::Torch, { x, y - 1, z }, { 0, 1, 0 }, { x + 0.5, y, z + 0.5 }));
    assert(manager.getBlock(x, y, z) == Blocks::Torch);
    assert(blockLightOf(manager.getLight(x + 1, y, z)) >= 12);
    assert(manager.blockBoxes(x, y, z, BoxKind::Collision).empty());
    assert(!manager.blockBoxes(x, y, z, BoxKind::Selection).empty());
    assert(manager.setBlock(x, y - 1, z, Air));
    assert(manager.getBlock(x, y, z) == Air);
    assert(blockLightOf(manager.getLight(x + 1, y, z)) == 0);
    assert(manager.setBlock(x, y - 1, z, Blocks::Stone));

    assert(place(manager, Blocks::OakDoor, { x + 2, y - 1, z }, { 0, 1, 0 }, { x + 2.5, y, z + 0.5 }));
    assert(blockDefinition(manager.getBlock(x + 2, y, z)).shape == BlockShape::Door);
    assert(doorUpper(blockDefinition(manager.getBlock(x + 2, y + 1, z))));
    assert(manager.setBlock(x + 2, y + 1, z, Air));
    assert(manager.getBlock(x + 2, y, z) == Air);

    assert(place(manager, Blocks::OakDoor, { x + 2, y - 1, z }, { 0, 1, 0 }, { x + 2.5, y, z + 0.5 }));
    const auto get = [&](int bx, int by, int bz) { return manager.getBlock(bx, by, bz); };
    const std::vector<PlacedBlock> toggled = toggleInteractive({ x + 2, y, z }, get);
    assert(toggled.size() == 2 && manager.setBlocks(toggled));
    assert(doorOpen(blockDefinition(manager.getBlock(x + 2, y, z))) && doorOpen(blockDefinition(manager.getBlock(x + 2, y + 1, z))));
    assert(manager.setBlock(x + 2, y - 1, z, Air));
    assert(manager.getBlock(x + 2, y, z) == Air && manager.getBlock(x + 2, y + 1, z) == Air);

    for (int level = 0; level < 4; ++level)
        assert(manager.setBlock(x + 4, y + level, z, Blocks::Stone));
    assert(place(manager, Blocks::Ladder, { x + 4, y, z }, { -1, 0, 0 }, { x + 4.0, y + 0.5, z + 0.5 }));
    assert(place(manager, Blocks::Ladder, { x + 4, y + 1, z }, { -1, 0, 0 }, { x + 4.0, y + 1.5, z + 0.5 }));
    assert(isClimbable(manager.getBlock(x + 3, y, z)) && isClimbable(manager.getBlock(x + 3, y + 1, z)));
    assert(manager.setBlock(x + 4, y + 1, z, Air));
    assert(isClimbable(manager.getBlock(x + 3, y, z)) && manager.getBlock(x + 3, y + 1, z) == Air);

    assert(manager.setBlock(x + 6, y, z, withState(Blocks::FirstSlab, 0)));
    assert(manager.blockBoxes(x + 6, y, z, BoxKind::Collision).count == 1);
    assert(manager.blockBoxes(x + 6, y, z, BoxKind::Collision).items[0].y1 == 8);
    assert(skyLightOf(manager.getLight(x + 6, y, z)) == MaxLight);
    assert(!manager.setBlock(x + 6, y, z, withState(Blocks::FirstSlab, 0)));
    assert(manager.setBlock(x + 8, y + 3, z + 8, withState(Blocks::FirstSlab, 0)));
    const int shaded = skyLightOf(manager.getLight(x + 8, y + 2, z + 8));
    assert(shaded > 0 && shaded < MaxLight);
    assert(skyLightOf(manager.getLight(x + 8, y + 3, z + 8)) == MaxLight);
    assert(manager.setBlock(x + 7, y, z, withState(Blocks::FirstStairs, makeStairState(East, 0))));
    assert(manager.setBlock(x + 8, y, z, withState(Blocks::FirstStairs, makeStairState(North, 0))));
    assert(volume(manager.blockBoxes(x + 7, y, z, BoxKind::Collision)) == 16 * 16 * 8 + 8 * 8 * 8);

    assert(manager.setBlock(x, y, z + 3, Blocks::Stone));
    assert(manager.setBlock(x + 1, y, z + 3, withState(Blocks::FirstSlab, 0)));
    assert(manager.setBlock(x, y + 1, z + 3, Blocks::OakFence));
    assert(manager.blockBoxes(x, y + 1, z + 3, BoxKind::Collision).items[0].y1 == 24);

    const std::array<PlacedBlock, 2> invalid{ { { { x, y + 5, z }, Blocks::Stone },
                                                { { x, y + 6, z }, static_cast<BlockId>(Blocks::LastBlock + 1) } } };
    assert(!manager.setBlocks(invalid));
    assert(manager.getBlock(x, y + 5, z) == Air);
}

void testMeshing()
{
    ChunkManager manager(1);
    const Site site = prepareSite(manager);
    const int x = site.x;
    const int y = Site::y;
    const int z = site.z;
    assert(manager.setBlock(x, y, z, Blocks::Stone));
    assert(manager.setBlock(x + 1, y, z, withState(Blocks::FirstSlab, 0)));
    assert(manager.setBlock(x + 3, y, z, withState(Blocks::FirstStairs, makeStairState(North, 0))));
    assert(manager.setBlock(x + 5, y, z, Blocks::Glass));
    assert(manager.setBlock(x + 7, y, z, Blocks::OakFence));
    assert(manager.setBlock(x + 7, y, z + 2, Blocks::Torch));

    manager.scheduleDirtyMeshes(2000);
    manager.waitForMeshingIdle();
    const Int3 chunk{ floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
    VoxelMeshData mesh;
    bool found = false;
    for (ChunkMeshBuildResult& result : manager.takeCompletedMeshResults()) {
        if (result.coordinate == chunk) {
            mesh = std::move(result.mesh);
            found = true;
        }
    }
    assert(found && !mesh.empty());

    const float localX = static_cast<float>(x - chunk.x * ChunkSize);
    const float localY = static_cast<float>(y - chunk.y * ChunkSize);
    int stoneEastFace = 0;
    int slabTop = 0;
    int glassFaces = 0;
    for (const VoxelVertex& vertex : mesh.vertices) {
        const bool inY = vertex.position.y >= localY - 0.001f && vertex.position.y <= localY + 1.001f;
        if (!inY)
            continue;
        if (vertex.normal.x > 0.5f && std::abs(vertex.position.x - (localX + 1.0f)) < 0.001f) {
            ++stoneEastFace;
            assert(vertex.skyLight > 100);
        }
        if (vertex.normal.y > 0.5f && std::abs(vertex.position.y - (localY + 0.5f)) < 0.001f && vertex.position.x >= localX + 0.999f &&
            vertex.position.x <= localX + 2.001f)
            ++slabTop;
        if (vertex.position.x >= localX + 4.999f && vertex.position.x <= localX + 6.001f)
            ++glassFaces;
    }
    assert(stoneEastFace == 4);
    assert(slabTop == 4);
    assert(glassFaces > 0);
    assert(mesh.groupStart[kCutoutGroup + 1] > mesh.groupStart[kCutoutGroup]);
}

void testPersistence()
{
    const std::filesystem::path folder = std::filesystem::temp_directory_path() / "arkvion_building_blocks_world";
    std::filesystem::remove_all(folder);
    const std::array<BlockId, 6> row{
        withState(Blocks::FirstStairs, makeStairState(South, 1)),       withState(Blocks::FirstSlab, 1),
        withState(Blocks::OakGate, makeGateState(West, true)),          Blocks::Glass,
        withState(Blocks::Torch, static_cast<std::uint8_t>(1 + North)), Blocks::StoneBricks,
    };
    int baseX = 0;
    int baseZ = 0;
    {
        WorldStorage storage(folder);
        ChunkManager manager(1);
        manager.setStorage(&storage);
        const Site site = prepareSite(manager);
        baseX = site.x;
        baseZ = site.z;
        assert(manager.setBlock(baseX + 4, Site::y, baseZ + 4, Blocks::Stone));
        for (std::size_t i = 0; i < row.size(); ++i)
            assert(manager.setBlock(baseX + static_cast<int>(i), Site::y, baseZ + 3, row[i]));
        manager.loadAround({ floorDiv(baseX, ChunkSize) + 10, 0, floorDiv(baseZ, ChunkSize) }, 1);
        assert(manager.unsavedColumns() == 0);
        assert(storage.flush());
    }

    WorldStorage storage(folder);
    ChunkManager manager(1);
    manager.setStorage(&storage);
    manager.initializeStarterWorld();
    for (std::size_t i = 0; i < row.size(); ++i)
        assert(manager.getBlock(baseX + static_cast<int>(i), Site::y, baseZ + 3) == row[i]);
    std::filesystem::remove_all(folder);
}
}

void testDecorPieces()
{
    Grid grid;
    const Int3 floor{ 0, -1, 0 };
    const Int3 up{ 0, 1, 0 };

    assert(Blocks::LastBlock >= Blocks::FirstBeam + 27);
    for (const BlockId id : { Blocks::OakTrapdoor, Blocks::WhiteCarpet, Blocks::Lantern, Blocks::Chest, Blocks::OakSign,
                              Blocks::WhiteBanner, Blocks::OakBeam })
        assert(blockDefinition(id).category != BlockCategory::Hidden && itemOf(id) == id);
    assert(blockDefinition(Blocks::Lantern).lightEmission == 15 && !blockDefinition(Blocks::Lantern).solid);
    assert(blockDefinition(withState(Blocks::Lantern, 1)).category == BlockCategory::Hidden);

    const BlockId closedBottom = withState(Blocks::OakTrapdoor, makeTrapdoorState(North, false, false));
    const BlockId closedTop = withState(Blocks::OakTrapdoor, makeTrapdoorState(North, false, true));
    const BlockId openNorth = withState(Blocks::OakTrapdoor, makeTrapdoorState(North, true, false));
    assert(hasBox(shapeBoxes(closedBottom, BoxKind::Collision), { 0, 0, 0, 16, 3, 16 }));
    assert(hasBox(shapeBoxes(closedTop, BoxKind::Collision), { 0, 13, 0, 16, 16, 16 }));
    assert(hasBox(shapeBoxes(openNorth, BoxKind::Collision), { 0, 0, 0, 16, 16, 3 }));
    assert(hasBox(shapeBoxes(withState(Blocks::OakTrapdoor, makeTrapdoorState(East, true, false)), BoxKind::Selection),
                  { 13, 0, 0, 16, 16, 16 }));
    assert(blockDefinition(closedBottom).lightOpacity == kPartialLight && blockDefinition(openNorth).lightOpacity == 0);

    const auto sideTrapdoor = planPlacement(request(Blocks::OakTrapdoor, { 1, 0, 0 }, { -1, 0, 0 }, { 1.0, 0.8, 0.5 }), grid);
    grid.set(1, 0, 0, Blocks::Stone);
    const auto wallTrapdoor = planPlacement(request(Blocks::OakTrapdoor, { 1, 0, 0 }, { -1, 0, 0 }, { 1.0, 0.8, 0.5 }), grid);
    assert(wallTrapdoor && blockDefinition(wallTrapdoor->blocks[0].id).state == makeTrapdoorState(East, false, true));
    (void)sideTrapdoor;
    const auto floorTrapdoor = planPlacement(request(Blocks::OakTrapdoor, floor, up, { 0.5, 0.0, 0.5 }, 0.0f), grid);
    assert(floorTrapdoor && blockDefinition(floorTrapdoor->blocks[0].id).state == makeTrapdoorState(East, false, false));
    const auto toggled =
        toggleInteractive({ 0, 0, 0 }, [&](int x, int y, int z) { return x == 0 && y == 0 && z == 0 ? closedBottom : grid(x, y, z); });
    assert(toggled.size() == 1 && trapdoorOpen(blockDefinition(toggled[0].id)) && isInteractive(closedBottom));

    const auto carpet = planPlacement(request(Blocks::WhiteCarpet, floor, up, { 0.5, 0.0, 0.5 }), grid);
    assert(carpet && carpet->blocks[0].id == Blocks::WhiteCarpet);
    assert(volume(shapeBoxes(Blocks::WhiteCarpet, BoxKind::Collision)) == 16 * 16);
    grid.set(0, 0, 0, Blocks::OakFence);
    assert(!planPlacement(request(Blocks::WhiteCarpet, { 0, 0, 0 }, up, { 0.5, 1.0, 0.5 }), grid));
    grid.cells.erase({ 0, 0, 0 });

    const auto standing = planPlacement(request(Blocks::Lantern, floor, up, { 0.5, 0.0, 0.5 }), grid);
    assert(standing && blockDefinition(standing->blocks[0].id).state == 0);
    assert(shapeBoxes(Blocks::Lantern, BoxKind::Collision).empty() && !shapeBoxes(Blocks::Lantern, BoxKind::Selection).empty());
    assert(!planPlacement(request(Blocks::Lantern, { 0, 1, 0 }, { 0, -1, 0 }, { 0.5, 1.0, 0.5 }), grid));
    grid.set(0, 3, 0, Blocks::Stone);
    const auto hung = planPlacement(request(Blocks::Lantern, { 0, 3, 0 }, { 0, -1, 0 }, { 0.5, 3.0, 0.5 }), grid);
    assert(hung && hung->blocks[0].cell == (Int3{ 0, 2, 0 }) && blockDefinition(hung->blocks[0].id).state == 1);
    assert(hasBox(shapeBoxes(hung->blocks[0].id, BoxKind::Selection), { 7, 13, 7, 9, 16, 9 }));
    grid.cells.erase({ 0, 3, 0 });

    assert(volume(shapeBoxes(Blocks::Chest, BoxKind::Collision)) == 14 * 14 * 14);
    assert(planPlacement(request(Blocks::Chest, floor, up, { 0.5, 0.0, 0.5 }), grid));

    const auto sign = planPlacement(request(Blocks::OakSign, { 1, 0, 0 }, { -1, 0, 0 }, { 1.0, 0.5, 0.5 }), grid);
    assert(sign && blockDefinition(sign->blocks[0].id).state == West);
    assert(hasBox(shapeBoxes(sign->blocks[0].id, BoxKind::Selection), { 14, 6, 1, 16, 14, 15 }));
    assert(shapeBoxes(sign->blocks[0].id, BoxKind::Collision).empty());
    assert(!planPlacement(request(Blocks::OakSign, floor, up, { 0.5, 0.0, 0.5 }), grid));
    const BlockId eastSign = withState(Blocks::OakSign, East);
    assert(hasBox(shapeBoxes(eastSign, BoxKind::Selection), { 0, 6, 1, 2, 14, 15 }));
    const BlockId northBanner = withState(Blocks::WhiteBanner, North);
    assert(shapeBoxes(northBanner, BoxKind::Selection).count == 2 &&
           hasBox(shapeBoxes(northBanner, BoxKind::Selection), { 2, 0, 15, 14, 14, 16 }));
    assert(hasBox(shapeBoxes(withState(Blocks::WhiteBanner, South), BoxKind::Selection), { 2, 0, 0, 14, 14, 1 }));
    assert(planPlacement(request(Blocks::WhiteBanner, { 1, 0, 0 }, { -1, 0, 0 }, { 1.0, 0.5, 0.5 }), grid));

    const auto beamX = planPlacement(request(Blocks::OakBeam, floor, up, { 0.5, 0.0, 0.5 }, 0.0f), grid);
    assert(beamX && blockDefinition(beamX->blocks[0].id).state == makeBeamState(false, false));
    assert(hasBox(shapeBoxes(beamX->blocks[0].id, BoxKind::Collision), { 0, 0, 5, 16, 6, 11 }));
    const auto beamZ =
        planPlacement(request(Blocks::OakBeam, { 0, 3, 0 }, { 0, -1, 0 }, { 0.5, 3.0, 0.5 }, std::numbers::pi_v<float> * 0.5f), grid);
    assert(beamZ && blockDefinition(beamZ->blocks[0].id).state == makeBeamState(true, true));
    assert(hasBox(shapeBoxes(beamZ->blocks[0].id, BoxKind::Collision), { 5, 10, 0, 11, 16, 16 }));

    Grid fixtures;
    fixtures.set(0, 0, 0, Blocks::WhiteCarpet);
    fixtures.set(2, 0, 0, Blocks::Lantern);
    fixtures.set(4, 2, 0, withState(Blocks::Lantern, 1));
    fixtures.set(4, 3, 0, Blocks::Stone);
    fixtures.set(6, 0, 0, withState(Blocks::OakSign, West));
    fixtures.set(7, 0, 0, Blocks::Stone);
    fixtures.set(8, 0, 0, Blocks::OakBeam);
    for (const Int3 cell : { Int3{ 0, 0, 0 }, Int3{ 2, 0, 0 }, Int3{ 4, 2, 0 }, Int3{ 6, 0, 0 } })
        assert(dependsOnSupport(fixtures(cell.x, cell.y, cell.z)) && !lostSupport(cell, fixtures));
    assert(!dependsOnSupport(Blocks::OakBeam) && !dependsOnSupport(Blocks::Chest));
    fixtures.set(0, -1, 0, Air);
    fixtures.set(2, -1, 0, Air);
    fixtures.set(4, 3, 0, Air);
    fixtures.set(7, 0, 0, Air);
    for (const Int3 cell : { Int3{ 0, 0, 0 }, Int3{ 2, 0, 0 }, Int3{ 4, 2, 0 }, Int3{ 6, 0, 0 } })
        assert(lostSupport(cell, fixtures));
    assert(unsupportedAround({ 7, 0, 0 }, fixtures, {}).size() == 1);

    assert(!PrecipitationCeiling::stopsPrecipitation(Blocks::Lantern) && !PrecipitationCeiling::stopsPrecipitation(Blocks::WhiteCarpet));
    assert(PrecipitationCeiling::stopsPrecipitation(Blocks::Chest) && PrecipitationCeiling::stopsPrecipitation(Blocks::OakBeam));
}

int main()
{
    testRegistry();
    testShapes();
    testFacing();
    testPlacement();
    testToggle();
    testSupportCascade();
    testDecorPieces();
    testRaycastBoxes();
    testWorldEditing();
    testMeshing();
    testPersistence();
    std::cout << "Building blocks smoke passed\n";
    return 0;
}

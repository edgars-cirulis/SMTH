#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/Fluids.hpp"

#include "TempWorld.hpp"

#include <array>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <map>

using namespace Engine::Voxel;

namespace {
struct Region {
    int x0 = 0;
    int y0 = 0;
    int z0 = 0;
    static constexpr int kRadius = 12;
    static constexpr int kThickness = 4;
};

void settle(FluidSimulation& fluids, ChunkManager& world)
{
    for (int i = 0; i < 6000; ++i) {
        for (const Int3 changed : world.takeChanges())
            fluids.notify(changed);
        fluids.step(world);
        if (fluids.idle() && world.takeChanges().empty())
            break;
    }
}

using Snapshot = std::map<std::array<int, 3>, BlockId>;

Snapshot snapshot(const ChunkManager& world, const Region& region)
{
    Snapshot cells;
    for (int dz = -Region::kRadius; dz <= Region::kRadius; ++dz)
        for (int dx = -Region::kRadius; dx <= Region::kRadius; ++dx)
            for (int dy = -Region::kThickness; dy <= 10; ++dy)
                cells[{ dx, dy, dz }] = world.getBlock(region.x0 + dx, region.y0 + dy, region.z0 + dz);
    return cells;
}

int waterCount(const Snapshot& cells)
{
    int count = 0;
    for (const auto& [at, id] : cells)
        if (isWater(id))
            ++count;
    return count;
}

int differences(const Snapshot& a, const Snapshot& b)
{
    int count = 0;
    for (const auto& [at, id] : a)
        if (b.at(at) != id)
            ++count;
    return count;
}

void edit(ChunkManager& world, FluidSimulation& fluids, const Region& region, int dx, int dy, int dz, BlockId id)
{
    assert(world.setBlock(region.x0 + dx, region.y0 + dy, region.z0 + dz, id));
    for (const Int3 changed : world.takeChanges())
        fluids.notify(changed);
}
}

int main()
{
    Testing::TempFolder folder("csos_water_persistence_world");
    WorldStorage firstStorage(folder.path());
    ChunkManager first{ 1 };
    first.setStorage(&firstStorage);
    FluidSimulation fluids;
    const StarterWorldStats stats = first.initializeStarterWorld();
    Region region;
    region.x0 = stats.spawnX;
    region.z0 = stats.spawnZ;
    region.y0 = stats.spawnGroundY + 24;
    for (int z = region.z0 - Region::kRadius - 1; z <= region.z0 + Region::kRadius + 1; ++z) {
        for (int x = region.x0 - Region::kRadius - 1; x <= region.x0 + Region::kRadius + 1; ++x) {
            for (int y = region.y0 - Region::kThickness; y < region.y0; ++y)
                first.setBlock(x, y, z, Blocks::Stone, ChunkManager::LightUpdate::Later);
            for (int y = region.y0; y <= region.y0 + 10; ++y)
                first.setBlock(x, y, z, Air, ChunkManager::LightUpdate::Later);
        }
    }
    first.updateLight();
    first.takeChanges();

    edit(first, fluids, region, 0, 0, 0, Blocks::Water);
    settle(fluids, first);
    edit(first, fluids, region, 2, 0, 1, Blocks::Dirt);
    edit(first, fluids, region, 0, 1, 0, Blocks::Stone);
    settle(fluids, first);
    const Snapshot before = snapshot(first, region);
    assert(waterCount(before) > 20);

    assert(first.saveModifiedColumns() == 0);
    assert(firstStorage.flush());

    WorldStorage secondStorage(folder.path());
    ChunkManager second{ 1 };
    second.setStorage(&secondStorage);
    FluidSimulation reloadedFluids;
    second.initializeStarterWorld();
    const Snapshot restored = snapshot(second, region);
    std::printf("water before %d restored %d differences %d\n", waterCount(before), waterCount(restored), differences(before, restored));
    assert(differences(before, restored) == 0);

    settle(reloadedFluids, second);
    const Snapshot resettled = snapshot(second, region);
    std::printf("after resettle: water %d differences %d\n", waterCount(resettled), differences(before, resettled));
    assert(differences(before, resettled) == 0);
    return 0;
}

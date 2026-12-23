#ifdef NDEBUG
#undef NDEBUG
#endif
#include <cassert>
#include <cstdio>
#include <map>
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/Fluids.hpp"
using namespace Engine::Voxel;
int main()
{
    ChunkManager world{ 1 };
    FluidSimulation fluids;
    const StarterWorldStats stats = world.initializeStarterWorld();
    const int x0 = stats.spawnX, z0 = stats.spawnZ, y0 = stats.spawnGroundY + 24;
    const int R = 8;
    for (int z = z0 - R - 2; z <= z0 + R + 2; ++z)
        for (int x = x0 - R - 2; x <= x0 + R + 2; ++x) {
            for (int y = y0 - 6; y < y0 - 3; ++y)
                world.setBlock(x, y, z, Blocks::Stone, ChunkManager::LightUpdate::Later);
            for (int y = y0 - 3; y <= y0 + 8; ++y) {
                const bool wall = std::abs(x - x0) > R || std::abs(z - z0) > R;
                world.setBlock(x, y, z, wall ? (y <= y0 ? Blocks::Stone : Air) : (y <= y0 ? Blocks::Water : Air),
                               ChunkManager::LightUpdate::Later);
            }
        }
    world.updateLight();
    world.takeChanges();
    auto count = [&] {
        std::map<int, int> m;
        for (int z = z0 - R - 2; z <= z0 + R + 2; ++z)
            for (int x = x0 - R - 2; x <= x0 + R + 2; ++x)
                for (int y = y0 - 4; y <= y0 + 8; ++y) {
                    BlockId b = world.getBlock(x, y, z);
                    if (isWater(b))
                        m[y - y0]++;
                }
        return m;
    };
    auto dump = [&](const char* tag) {
        std::printf("%s:", tag);
        for (auto& [y, c] : count())
            std::printf(" y%+d=%d", y, c);
        std::printf("\n");
    };
    auto settle = [&] {
        for (int i = 0; i < 4000; ++i) {
            for (const Int3 c : world.takeChanges())
                fluids.notify(c);
            fluids.step(world);
            if (fluids.idle() && world.takeChanges().empty())
                break;
        }
    };
    dump("initial");
    world.setBlock(x0, y0, z0, Blocks::Dirt);
    for (const Int3 c : world.takeChanges())
        fluids.notify(c);
    settle();
    dump("dirt in surface cell");
    world.setBlock(x0 + 3, y0 + 1, z0, Blocks::Dirt);
    for (const Int3 c : world.takeChanges())
        fluids.notify(c);
    settle();
    dump("dirt above surface");
    world.setBlock(x0 + 3, y0, z0 + 3, Blocks::Dirt);
    world.setBlock(x0 + 4, y0, z0 + 3, Blocks::Dirt);
    world.setBlock(x0 + 3, y0, z0 + 4, Blocks::Dirt);
    for (const Int3 c : world.takeChanges())
        fluids.notify(c);
    settle();
    dump("three more");
    for (int dx = -2; dx <= 2; ++dx) {
        for (int dz = -2; dz <= 2; ++dz)
            std::printf("%3d", int(world.getBlock(x0 + dx, y0, z0 + dz)));
        std::printf("\n");
    }
    return 0;
}

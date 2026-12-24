#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <iostream>
#include <random>
#include <thread>
#include <vector>

using namespace Engine::Voxel;

namespace {
constexpr std::uint32_t kSeed = 36u;

void pause()
{
    std::this_thread::sleep_for(std::chrono::milliseconds(1));
}

bool idle(ChunkManager& manager, Int3 center, int radius, std::size_t columnsPerCall)
{
    const ChunkStreamingStats stats = manager.updateStreaming(center, radius, columnsPerCall);
    return stats.pendingColumns == 0 && stats.generatedColumns == 0 && stats.restoredChunks == 0 && manager.pendingLightColumns() == 0;
}

void settle(ChunkManager& manager, Int3 center, int radius, std::size_t columnsPerCall = 2)
{
    int quiet = 0;
    for (int guard = 0; guard < 200000; ++guard) {
        quiet = idle(manager, center, radius, columnsPerCall) ? quiet + 1 : 0;
        if (quiet >= 3) {
            assert(manager.debugStats().pendingLightColumns == 0);
            return;
        }
        pause();
    }
    assert(false && "streaming never settled");
}

std::size_t drainMeshes(ChunkManager& manager)
{
    std::size_t total = 0;
    for (int guard = 0; guard < 200000; ++guard) {
        const std::size_t scheduled = manager.scheduleDirtyMeshes(64);
        std::size_t uploaded = 0;
        for (const ChunkMeshBuildResult& result : manager.takeCompletedMeshResults())
            uploaded += manager.markMeshUploaded(result) ? 1 : 0;
        total += uploaded;
        if (scheduled == 0 && uploaded == 0 && manager.outstandingMeshJobs() == 0) {
            if (manager.takeCompletedMeshResults().empty() && manager.scheduleDirtyMeshes(1) == 0)
                return total;
        }
        pause();
    }
    assert(false && "a dirty chunk never became meshable");
    return total;
}

std::uint64_t hashColumns(const ChunkManager& manager, Int3 center, int radius, bool light)
{
    std::uint64_t hash = 1469598103934665603ull;
    for (int z = (center.z - radius) * ChunkSize; z < (center.z + radius + 1) * ChunkSize; ++z) {
        for (int x = (center.x - radius) * ChunkSize; x < (center.x + radius + 1) * ChunkSize; ++x) {
            for (int y = WorldMinY; y <= WorldMaxY; ++y) {
                const std::uint64_t value = light ? manager.getLight(x, y, z) : manager.getBlockOr(x, y, z, Air);
                hash = (hash ^ value) * 1099511628211ull;
            }
        }
    }
    return hash;
}

bool sameInterior(const ChunkManager& a, const ChunkManager& b, Int3 center, int radius)
{
    return hashColumns(a, center, radius, false) == hashColumns(b, center, radius, false) &&
           hashColumns(a, center, radius, true) == hashColumns(b, center, radius, true);
}

int surfaceTop(const ChunkManager& manager, int x, int z)
{
    for (int y = WorldMaxY; y >= WorldMinY; --y) {
        if (blockDefinition(manager.getBlockOr(x, y, z, Air)).solid)
            return y;
    }
    return WorldMinY;
}

bool openToSky(const ChunkManager& manager, int x, int top, int z)
{
    for (int y = top + 1; y <= WorldMaxY; ++y) {
        if (manager.getBlockOr(x, y, z, Air) != Air)
            return false;
    }
    return true;
}

struct Spot {
    int x = 0;
    int z = 0;
    int top = 0;
    bool found = false;
};

Spot findOpenSpot(const ChunkManager& manager, int firstX, int width, int step, const std::vector<Spot>& used)
{
    for (int attempt = 0; attempt < 600; ++attempt) {
        const int x = firstX + (step * 37 + attempt * 11) % width;
        const int z = -40 + (step * 7 + attempt) % 80;
        if (!manager.isColumnLoaded(x >> 4, z >> 4))
            continue;
        bool crowded = false;
        for (const Spot& other : used)
            crowded = crowded || (std::abs(other.x - x) < 5 && std::abs(other.z - z) < 5);
        const int top = surfaceTop(manager, x, z);
        if (!crowded && top > WorldMinY + 8 && top < WorldMaxY - 12 && openToSky(manager, x, top, z))
            return { x, z, top, true };
    }
    return {};
}

void testMatchesSynchronousWhileWalking()
{
    const std::array<Int3, 4> stops{ { { 0, 0, 0 }, { 3, 0, 1 }, { 6, 0, 0 }, { 9, 0, -2 } } };
    for (const std::size_t workers : { std::size_t{ 1 }, std::size_t{ 3 } }) {
        ChunkManager reference(1);
        reference.initializeStarterWorld(kSeed);
        reference.setAsyncLighting(false);
        ChunkManager async(workers);
        async.initializeStarterWorld(kSeed);
        for (const Int3& stop : stops) {
            settle(reference, stop, 3);
            settle(async, stop, 3);
            assert(async.pendingLightColumns() == 0);
            const ChunkManager::WorldDigest expected = reference.digest();
            const ChunkManager::WorldDigest actual = async.digest();
            assert(expected.chunks == actual.chunks);
            assert(expected.blocks == actual.blocks);
            if (workers == 1)
                assert(expected.light == actual.light);
            assert(sameInterior(reference, async, stop, 2));
        }
    }
}

void testEveryDirtyChunkBecomesMeshable()
{
    ChunkManager manager(4);
    manager.initializeStarterWorld(kSeed);
    for (const Int3& stop : { Int3{ 0, 0, 0 }, Int3{ 2, 0, 2 }, Int3{ 5, 0, 3 } }) {
        for (int guard = 0; guard < 200000; ++guard) {
            const bool done = idle(manager, stop, 3, 4);
            manager.scheduleDirtyMeshes(16);
            for (const ChunkMeshBuildResult& result : manager.takeCompletedMeshResults())
                manager.markMeshUploaded(result);
            if (done)
                break;
            pause();
        }
        assert(manager.pendingLightColumns() == 0);
        drainMeshes(manager);
        assert(manager.scheduleDirtyMeshes(1) == 0);
    }
}

void testEditsDuringStreamingKeepTheirLight()
{
    constexpr int kEdits = 60;
    ChunkManager manager(3);
    manager.initializeStarterWorld(kSeed);
    settle(manager, { 0, 0, 0 }, 3);

    std::vector<Spot> shafts;
    std::vector<Spot> roofs;
    std::vector<Spot> lamps;
    std::vector<Spot> used;

    const Int3 target{ 4, 0, 0 };
    int step = 0;
    bool pendingSeen = false;
    for (int guard = 0; guard < 200000; ++guard) {
        const bool done = idle(manager, target, 3, 1);
        pendingSeen = pendingSeen || manager.pendingLightColumns() != 0;
        for (int burst = 0; burst < 2 && step < kEdits; ++burst, ++step) {
            const Spot spot = findOpenSpot(manager, 2 * ChunkSize, 5 * ChunkSize, step, used);
            if (!spot.found)
                continue;
            used.push_back(spot);
            const ChunkManager::LightUpdate mode = (step % 2 == 0) ? ChunkManager::LightUpdate::Later : ChunkManager::LightUpdate::Now;
            if (step % 3 == 0) {
                for (int i = 0; i < 3; ++i)
                    manager.setBlock(spot.x, spot.top - i, spot.z, Air, mode);
                shafts.push_back(spot);
            } else if (step % 3 == 1) {
                manager.setBlock(spot.x, spot.top + 4, spot.z, Blocks::Stone, mode);
                roofs.push_back(spot);
            } else {
                manager.setBlock(spot.x, spot.top + 1, spot.z, Blocks::Glowstone, mode);
                lamps.push_back(spot);
            }
            if (mode == ChunkManager::LightUpdate::Later)
                manager.updateLight();
        }
        if (done && step >= kEdits)
            break;
        pause();
    }
    assert(pendingSeen);
    settle(manager, target, 3);
    assert(!shafts.empty() && !roofs.empty() && !lamps.empty());

    for (const Spot& shaft : shafts) {
        assert(manager.getBlock(shaft.x, shaft.top - 2, shaft.z) == Air);
        assert(skyLightOf(manager.getLight(shaft.x, shaft.top - 2, shaft.z)) == 15);
    }
    for (const Spot& roof : roofs) {
        assert(manager.getBlock(roof.x, roof.top + 4, roof.z) == Blocks::Stone);
        assert(skyLightOf(manager.getLight(roof.x, roof.top + 5, roof.z)) == 15);
        assert(skyLightOf(manager.getLight(roof.x, roof.top + 3, roof.z)) < 15);
    }
    for (const Spot& lamp : lamps) {
        assert(manager.getBlock(lamp.x, lamp.top + 1, lamp.z) == Blocks::Glowstone);
        assert(blockLightOf(manager.getLight(lamp.x, lamp.top + 2, lamp.z)) == 14);
    }

    ChunkManager reference(1);
    reference.initializeStarterWorld(kSeed);
    reference.setAsyncLighting(false);
    settle(reference, target, 3);
    for (const Spot& shaft : shafts) {
        for (int i = 0; i < 3; ++i)
            reference.setBlock(shaft.x, shaft.top - i, shaft.z, Air);
    }
    for (const Spot& roof : roofs)
        reference.setBlock(roof.x, roof.top + 4, roof.z, Blocks::Stone);
    for (const Spot& lamp : lamps)
        reference.setBlock(lamp.x, lamp.top + 1, lamp.z, Blocks::Glowstone);
    assert(hashColumns(manager, target, 2, false) == hashColumns(reference, target, 2, false));
    assert(hashColumns(manager, target, 2, true) == hashColumns(reference, target, 2, true));
}

void testRandomEditStress()
{
    ChunkManager manager(3);
    manager.initializeStarterWorld(kSeed);
    std::mt19937 random(7);
    Int3 center{ 0, 0, 0 };
    std::vector<std::array<int, 4>> placed;
    for (int round = 0; round < 40; ++round) {
        center.x += (round % 5 == 4) ? -2 : 1;
        for (int calls = 0; calls < 8; ++calls) {
            manager.updateStreaming(center, 3, 2);
            for (int edit = 0; edit < 3; ++edit) {
                const int x = (center.x + static_cast<int>(random() % 5) - 2) * ChunkSize + static_cast<int>(random() % ChunkSize);
                const int z = (center.z + static_cast<int>(random() % 5) - 2) * ChunkSize + static_cast<int>(random() % ChunkSize);
                if (!manager.isColumnLoaded(x >> 4, z >> 4))
                    continue;
                const int y = surfaceTop(manager, x, z) + 1 + static_cast<int>(random() % 3);
                const BlockId id = (random() % 3 == 0) ? Blocks::Glowstone : ((random() % 2 == 0) ? Blocks::Stone : Air);
                const auto mode = (random() % 2 == 0) ? ChunkManager::LightUpdate::Later : ChunkManager::LightUpdate::Now;
                if (manager.setBlock(x, y, z, id, mode))
                    placed.push_back({ x, y, z, id });
                if (mode == ChunkManager::LightUpdate::Later && random() % 2 == 0)
                    manager.updateLight();
            }
            manager.scheduleDirtyMeshes(8);
            for (const ChunkMeshBuildResult& result : manager.takeCompletedMeshResults())
                manager.markMeshUploaded(result);
            if (random() % 4 == 0)
                pause();
        }
    }
    manager.updateLight();
    settle(manager, center, 3);
    drainMeshes(manager);
    assert(manager.pendingLightColumns() == 0);
    for (auto it = placed.rbegin(); it != placed.rend(); ++it) {
        const int x = (*it)[0];
        const int y = (*it)[1];
        const int z = (*it)[2];
        if (!manager.isColumnLoaded(x >> 4, z >> 4))
            continue;
        bool replaced = false;
        for (auto later = placed.rbegin(); later != it; ++later)
            replaced = replaced || ((*later)[0] == x && (*later)[1] == y && (*later)[2] == z);
        if (!replaced)
            assert(manager.getBlock(x, y, z) == static_cast<BlockId>((*it)[3]));
    }

    ChunkManager::WorldDigest first = manager.digest();
    manager.updateLight();
    settle(manager, center, 3);
    assert(manager.digest().blocks == first.blocks);
}

void testAwayAndBackRestoresTheWorld()
{
    const Int3 home{ 0, 0, 0 };
    const Int3 away{ 11, 0, 4 };
    ChunkManager reference(1);
    reference.initializeStarterWorld(kSeed);
    reference.setAsyncLighting(false);
    ChunkManager async(3);
    async.initializeStarterWorld(kSeed);

    settle(reference, home, 2);
    settle(async, home, 2);
    const std::uint64_t before = hashColumns(async, home, 2, false);
    for (const Int3& stop : { away, home, away, home }) {
        settle(reference, stop, 2);
        settle(async, stop, 2);
        assert(async.pendingLightColumns() == 0);
        assert(sameInterior(reference, async, stop, 1));
    }
    assert(hashColumns(async, home, 2, false) == before);
}

void testResetDiscardsRunningJobs()
{
    for (const std::size_t workers : { std::size_t{ 1 }, std::size_t{ 3 } }) {
        ChunkManager manager(workers);
        manager.initializeStarterWorld(kSeed);
        for (int i = 0; i < 30; ++i) {
            manager.updateStreaming({ 0, 0, 0 }, 3, 4);
            if (manager.pendingLightColumns() != 0)
                break;
            pause();
        }
        manager.initializeStarterWorld(kSeed + 1);
        assert(manager.pendingLightColumns() == 0);
        settle(manager, { 0, 0, 0 }, 2);

        ChunkManager fresh(workers);
        fresh.initializeStarterWorld(kSeed + 1);
        fresh.setAsyncLighting(false);
        settle(fresh, { 0, 0, 0 }, 2);
        assert(manager.digest().blocks == fresh.digest().blocks);
        assert(sameInterior(manager, fresh, { 0, 0, 0 }, 1));
    }
}

void testLoadAroundLeavesLightingIdle()
{
    ChunkManager reference(1);
    reference.initializeStarterWorld(kSeed);
    reference.setAsyncLighting(false);
    reference.loadAround({ 2, 0, -1 }, 3);

    ChunkManager async(2);
    async.initializeStarterWorld(kSeed);
    async.loadAround({ 2, 0, -1 }, 3);
    assert(async.pendingLightColumns() == 0);
    assert(async.debugStats().pendingLightColumns == 0);
    async.waitForLightingIdle();
    assert(async.digest().blocks == reference.digest().blocks);
    assert(sameInterior(reference, async, { 2, 0, -1 }, 2));
}

void testEveryMeshComesBack()
{
    ChunkManager manager(2);
    manager.initializeStarterWorld(kSeed);
    settle(manager, { 0, 0, 0 }, 3);
    const std::size_t meshes = drainMeshes(manager);
    assert(meshes > 100);
    manager.remeshAll();
    assert(drainMeshes(manager) == meshes);
    manager.remeshAll();
    manager.scheduleDirtyMeshes(16);
    manager.remeshAll();
    assert(drainMeshes(manager) == meshes);

    manager.scheduleDirtyMeshes(16);
    manager.closeWorld();
    assert(manager.debugStats().activeChunks == 0 && drainMeshes(manager) == 0);
    manager.initializeStarterWorld(kSeed);
    settle(manager, { 0, 0, 0 }, 3);
    assert(drainMeshes(manager) == meshes);
}
}

int main()
{
    testMatchesSynchronousWhileWalking();
    testEveryDirtyChunkBecomesMeshable();
    testEditsDuringStreamingKeepTheirLight();
    testRandomEditStress();
    testAwayAndBackRestoresTheWorld();
    testResetDiscardsRunningJobs();
    testLoadAroundLeavesLightingIdle();
    testEveryMeshComesBack();
    std::cout << "lighting_async_smoke passed\n";
    return 0;
}

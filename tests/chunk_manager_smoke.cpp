#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>
#include <cassert>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <limits>
#include <thread>

using namespace Engine::Voxel;

namespace {
void testStreamingIsAsynchronous()
{
    constexpr std::uint32_t kSeed = 0x5EEDu;
    ChunkManager manager(2);
    manager.initializeStarterWorld(kSeed);
    const Int3 center{ 40, 0, -40 };
    assert(!manager.isSolidBlock(center.x * ChunkSize + 8, 0, center.z * ChunkSize + 8));

    const ChunkStreamingStats idle = manager.updateStreaming(center, 2, 0);
    assert(idle.generatedColumns == 0 && idle.pendingColumns == 0);

    const ChunkStreamingStats first = manager.updateStreaming(center, 2, 1);
    assert(first.generatedColumns == 0);
    assert(first.pendingColumns > 0);
    assert(manager.debugStats().pendingColumns == first.pendingColumns);

    std::size_t added = 0;
    for (int guard = 0; guard < 100000 && added < 25; ++guard) {
        const ChunkStreamingStats step = manager.updateStreaming(center, 2, 1);
        assert(step.generatedColumns <= 1);
        added += step.generatedColumns;
        if (step.generatedColumns == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(added == 25);
    assert(manager.isSolidBlock(center.x * ChunkSize + 8, WorldMinY, center.z * ChunkSize + 8));
    assert(manager.updateStreaming(center, 2, 1).pendingColumns == 0);

    VoxelWorld reference;
    OverworldConfig config = manager.overworldConfig();
    generateColumn(reference, config, center.x + 1, center.z - 2);
    for (const Int3& coord : reference.chunkCoordinates()) {
        const VoxelChunk* expected = reference.findChunk(coord);
        for (int i = 0; i < ChunkSize; i += 5) {
            const int x = coord.x * ChunkSize + i;
            const int y = coord.y * ChunkSize + (i * 7) % ChunkSize;
            const int z = coord.z * ChunkSize + (i * 3) % ChunkSize;
            assert(manager.getBlock(x, y, z) == expected->data()[VoxelChunk::indexOf(i, (i * 7) % ChunkSize, (i * 3) % ChunkSize)]);
        }
    }

    ChunkManager walker(1);
    walker.initializeStarterWorld(kSeed);
    const ChunkStreamingStats queued = walker.updateStreaming({ 60, 0, 0 }, 6, 4);
    assert(queued.pendingColumns > 0);
    const ChunkStreamingStats moved = walker.loadAround({ -60, 0, 0 }, 1);
    assert(moved.pendingColumns == 0);
    assert(walker.debugStats().pendingColumns == 0);
    assert(!walker.isSolidBlock(60 * ChunkSize + 8, 0, 8));

    walker.updateStreaming({ 20, 0, 20 }, 4, 4);
    walker.initializeStarterWorld(kSeed + 1);
    assert(walker.debugStats().pendingColumns == 0);
    walker.loadAround({ 0, 0, 0 }, 1);
    assert(walker.debugStats().pendingColumns == 0);
    walker.updateStreaming({ 30, 0, 30 }, 8, 1);
}
void testStreamedColumnsAreContiguous()
{
    ChunkManager walker(2);
    walker.initializeStarterWorld(0x5EEDu);
    const std::array<Int3, 6> stops{ { { 0, 0, 0 }, { 9, 0, -4 }, { -7, 0, 5 }, { 0, 0, 0 }, { 40, 0, 40 }, { -28, 0, 8 } } };
    const auto allLoaded = [&walker](const Int3& stop) {
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                if (!walker.isColumnLoaded(stop.x + dx, stop.z + dz))
                    return false;
        return true;
    };
    for (const Int3& stop : stops) {
        for (int guard = 0; guard < 20000 && !allLoaded(stop); ++guard) {
            walker.updateStreaming(stop, 2, 8);
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
        assert(allLoaded(stop));
        for (int dz = -2; dz <= 2; ++dz)
            for (int dx = -2; dx <= 2; ++dx)
                assert(!walker.columnHasGap(stop.x + dx, stop.z + dz));
    }
}
}

int main()
{
    testStreamingIsAsynchronous();
    testStreamedColumnsAreContiguous();

    ChunkManager manager(2);
    const StarterWorldStats starter = manager.initializeStarterWorld(0xC05F05u);
    assert(starter.blocks > 0);
    assert(manager.debugStats().activeChunks >= 40);
    const ChunkManagerDebugStats initialDebugStats = manager.debugStats();
    assert(initialDebugStats.activeBlocks > 0);
    assert(initialDebugStats.workerCount == 2);
    assert(initialDebugStats.queuedMeshJobs == 0);
    assert(!manager.setBlock(0, 24, 0, static_cast<BlockId>(5000)));
    assert(manager.getBlock(0, 24, 0) != static_cast<BlockId>(5000));

    manager.scheduleDirtyMeshes(512);
    const ChunkManagerDebugStats liveDebugStats = manager.debugStats();
    assert(liveDebugStats.inFlightMeshJobs > 0);
    assert(liveDebugStats.queuedMeshJobs + liveDebugStats.runningMeshJobs + liveDebugStats.completedMeshJobs <=
           liveDebugStats.inFlightMeshJobs);
    assert(manager.outstandingMeshJobs() ==
           liveDebugStats.queuedMeshJobs + liveDebugStats.runningMeshJobs + liveDebugStats.completedMeshJobs);
    manager.waitForMeshingIdle();
    auto initial = manager.takeCompletedMeshResults();
    std::size_t uploaded = 0;
    for (const auto& result : initial) {
        assert(result.buildSucceeded);
        assert(manager.isResultCurrent(result));
        assert(manager.markMeshUploaded(result));
        if (!result.mesh.empty())
            ++uploaded;
    }
    assert(uploaded > 1);
    assert(manager.debugStats().dirtyChunks == 0);
    const ChunkManagerDebugStats meshedDebugStats = manager.debugStats();
    assert(meshedDebugStats.dirtyChunks == 0);
    assert(meshedDebugStats.runningMeshJobs == 0);
    assert(meshedDebugStats.queuedMeshJobs == 0);
    assert(meshedDebugStats.completedMeshJobs == 0);

    const BlockId stone = Blocks::Stone;
    assert(manager.setBlock(3, 90, 3, stone));
    assert(manager.setBlock(3, 200, 3, stone));
    const std::size_t interiorDirty = manager.debugStats().dirtyChunks;
    assert(interiorDirty >= 2);
    assert(manager.scheduleDirtyMeshes(64) == interiorDirty);
    manager.waitForMeshingIdle();
    auto interior = manager.takeCompletedMeshResults();
    assert(interior.size() == interiorDirty);
    for (const auto& result : interior) {
        assert(result.buildSucceeded && manager.isResultCurrent(result));
        assert(manager.markMeshUploaded(result));
    }

    assert(manager.setBlock(15, 90, 0, stone));
    const std::size_t borderDirty = manager.debugStats().dirtyChunks;
    assert(borderDirty >= 4);
    assert(manager.scheduleDirtyMeshes(64) == borderDirty);
    assert(manager.setBlock(15, 90, 0, Blocks::Dirt));
    manager.waitForMeshingIdle();
    auto edited = manager.takeCompletedMeshResults();
    bool observedStale = false;
    for (const auto& result : edited) {
        if (!manager.isResultCurrent(result)) {
            observedStale = true;
            continue;
        }
        assert(result.buildSucceeded);
        assert(manager.markMeshUploaded(result));
    }
    assert(observedStale || manager.debugStats().dirtyChunks > 0);

    manager.scheduleDirtyMeshes(64);
    manager.waitForMeshingIdle();
    auto finalEdit = manager.takeCompletedMeshResults();
    for (const auto& result : finalEdit) {
        assert(result.buildSucceeded);
        if (manager.isResultCurrent(result))
            assert(manager.markMeshUploaded(result));
    }

    const std::size_t beforeMove = manager.debugStats().activeChunks;
    manager.loadAround({ 12, 0, 12 }, 1);
    const std::size_t cachedAfterMove = manager.debugStats().cachedChunks;
    assert(cachedAfterMove > 0);
    assert(manager.debugStats().activeChunks < beforeMove + 40);

    manager.loadAround({ 0, 0, 0 }, 1);
    assert(manager.getBlock(15, 90, 0) == Blocks::Dirt);
    assert(manager.getBlock(3, 200, 3) == stone);
    assert(manager.isChunkRenderable({ 0, 1, 0 }));

    ChunkManager resetManager(1);
    assert(resetManager.initializeStarterWorld(0xC05F05u).blocks > 0);
    assert(resetManager.scheduleDirtyMeshes(8) > 0);
    resetManager.waitForMeshingIdle();
    const auto oldWorldMeshes = resetManager.takeCompletedMeshResults();
    assert(!oldWorldMeshes.empty());
    for (const auto& result : oldWorldMeshes)
        assert(resetManager.isResultCurrent(result));

    const StarterWorldStats replacementWorld = resetManager.initializeStarterWorld(0xBADC0DEu);
    assert(replacementWorld.blocks > 0);
    for (const auto& result : oldWorldMeshes) {
        assert(!resetManager.isResultCurrent(result));
        assert(!resetManager.markMeshUploaded(result));
    }

    assert(resetManager.scheduleDirtyMeshes(8) > 0);
    resetManager.waitForMeshingIdle();
    const auto replacementMeshes = resetManager.takeCompletedMeshResults();
    assert(!replacementMeshes.empty());
    for (const auto& result : replacementMeshes) {
        assert(result.buildSucceeded);
        assert(resetManager.isResultCurrent(result));
        assert(resetManager.markMeshUploaded(result));
    }

    std::cout << "ChunkManager smoke passed: initialMeshes=" << uploaded << " activeChunks=" << manager.debugStats().activeChunks
              << " cachedChunks=" << manager.debugStats().cachedChunks << " workers=" << manager.workerCount() << '\n';
    return 0;
}

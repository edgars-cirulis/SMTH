// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <cassert>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <limits>
#include <thread>
#include <vector>

using namespace Engine::Voxel;

namespace {

// Terrain is made by the workers: an update never waits for it, finished columns are added a few at a
// time, and what ends up in the world is what generateColumn makes.
void testStreamingIsAsynchronous()
{
    constexpr std::uint32_t kSeed = 0x5EEDu;
    ChunkManager manager(2);
    manager.initializeStarterWorld(kSeed);
    // Far from the starter area, so that nothing is in place yet.
    const Int3 center{ 40, 0, -40 };
    assert(!manager.isSolidBlock(center.x * ChunkSize + 8, 0, center.z * ChunkSize + 8));

    // Without a budget nothing is queued.
    const ChunkStreamingStats idle = manager.updateStreaming(center, 2, 0);
    assert(idle.generatedColumns == 0 && idle.pendingColumns == 0);

    // The first update queues the work and returns, adding at most what was asked for.
    const ChunkStreamingStats first = manager.updateStreaming(center, 2, 1);
    assert(first.generatedColumns == 0);  // Nothing can have been finished and added already.
    assert(first.pendingColumns > 0);
    assert(manager.debugStats().pendingColumns == first.pendingColumns);

    // Every call adds at most one column.
    std::size_t added = 0;
    for (int guard = 0; guard < 100000 && added < 25; ++guard) {
        const ChunkStreamingStats step = manager.updateStreaming(center, 2, 1);
        assert(step.generatedColumns <= 1);
        added += step.generatedColumns;
        if (step.generatedColumns == 0)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    assert(added == 25);
    assert(manager.isSolidBlock(center.x * ChunkSize + 8, WorldMinY,
                                center.z * ChunkSize + 8));  // The bedrock of the column under the player.
    assert(manager.updateStreaming(center, 2, 1).pendingColumns == 0);

    // The same terrain as the generator makes, wherever the column was made.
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

    // Walking away drops the columns that are still waiting, and walking on does not load them.
    ChunkManager walker(1);
    walker.initializeStarterWorld(kSeed);
    const ChunkStreamingStats queued = walker.updateStreaming({ 60, 0, 0 }, 6, 4);
    assert(queued.pendingColumns > 0);
    const ChunkStreamingStats moved = walker.loadAround({ -60, 0, 0 }, 1);
    assert(moved.pendingColumns == 0);
    assert(walker.debugStats().pendingColumns == 0);
    assert(!walker.isSolidBlock(60 * ChunkSize + 8, 0, 8));

    // Re-initializing while columns are being made starts clean and the old ones are never added.
    walker.updateStreaming({ 20, 0, 20 }, 4, 4);
    walker.initializeStarterWorld(kSeed + 1);
    assert(walker.debugStats().pendingColumns == 0);
    walker.loadAround({ 0, 0, 0 }, 1);
    assert(walker.debugStats().pendingColumns == 0);
    // Leaving with work in flight must not hang or crash.
    walker.updateStreaming({ 30, 0, 30 }, 8, 1);
}

}  // namespace

int main()
{
    testStreamingIsAsynchronous();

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

    // An edit rebuilds its own chunk and the chunks whose light it changes.
    const BlockId stone = Blocks::Stone;
    assert(manager.setBlock(3, 90, 3, stone));
    // The full Minecraft-height world permits edits above the generated
    // terrain sections; those upper sections must be restored independently.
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

    // A block on X+ and Z- chunk faces dirties the owner, both face neighbours,
    // and the diagonal neighbour whose AO halo also contains this voxel.
    assert(manager.setBlock(15, 90, 0, stone));
    const std::size_t borderDirty = manager.debugStats().dirtyChunks;
    assert(borderDirty >= 4);
    assert(manager.scheduleDirtyMeshes(64) == borderDirty);
    // Change the same boundary immediately. Any result captured before this
    // edit must be rejected by the revision token before GPU upload.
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

    // Drain any revision that changed while the first asynchronous job ran.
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
    // The edit was cached with the chunk and must survive an unload/reload.
    assert(manager.getBlock(15, 90, 0) == Blocks::Dirt);
    assert(manager.getBlock(3, 200, 3) == stone);
    assert(manager.isChunkRenderable({ 0, 1, 0 }));

    // Reinitializing the world invalidates mesh results already produced for
    // the previous seed, even if a chunk reuses the same coordinate/revision.
    ChunkManager resetManager(1);
    assert(resetManager.initializeStarterWorld(0xC05F05u).blocks > 0);
    assert(resetManager.scheduleDirtyMeshes(8) > 0);
    resetManager.waitForMeshingIdle();
    const auto firstMeshBatch = resetManager.takeCompletedMeshResults(1);
    const auto remainingMeshBatch = resetManager.takeCompletedMeshResults();
    assert(firstMeshBatch.size() == 1);
    assert(!remainingMeshBatch.empty());
    std::vector<ChunkMeshBuildResult> oldWorldMeshes;
    oldWorldMeshes.reserve(firstMeshBatch.size() + remainingMeshBatch.size());
    oldWorldMeshes.insert(oldWorldMeshes.end(), firstMeshBatch.begin(), firstMeshBatch.end());
    oldWorldMeshes.insert(oldWorldMeshes.end(), remainingMeshBatch.begin(), remainingMeshBatch.end());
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

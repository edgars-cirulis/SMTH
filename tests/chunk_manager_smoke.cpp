// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <cassert>
#include <cstddef>
#include <iostream>

using namespace Engine::Voxel;

int main()
{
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
    manager.updateStreaming({ 12, 0, 12 }, 1, 16);
    const std::size_t cachedAfterMove = manager.debugStats().cachedChunks;
    assert(cachedAfterMove > 0);
    assert(manager.debugStats().activeChunks < beforeMove + 40);

    manager.updateStreaming({ 0, 0, 0 }, 1, 16);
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

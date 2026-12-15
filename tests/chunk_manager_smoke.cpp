// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/ChunkManager.hpp"

#include <cassert>
#include <chrono>
#include <cstddef>
#include <iostream>
#include <thread>

using namespace Engine::Voxel;

int main()
{
    // Streaming generation must use the exact same elevation/configuration as
    // the initial finite starter-world generator; otherwise chunk seams appear.
    const BlockRegistry referenceBlocks = BlockRegistry::makeDefault();
    OverworldConfig referenceConfig{};
    referenceConfig.seed = 0xC05F05u;
    referenceConfig.minChunkX = 3;
    referenceConfig.maxChunkX = 3;
    referenceConfig.minChunkZ = 3;
    referenceConfig.maxChunkZ = 3;
    referenceConfig.baseHeight = 8;
    referenceConfig.heightVariation = 6;
    referenceConfig.generateTrees = false;
    VoxelWorld regionWorld;
    VoxelWorld streamedWorld;
    WorldGenerator::generateOverworld(regionWorld, referenceBlocks, referenceConfig);
    WorldGenerator::generateChunk(streamedWorld, referenceBlocks, referenceConfig, { 3, 0, 3 });
    for (int z = 3 * ChunkSize; z < 4 * ChunkSize; ++z)
        for (int x = 3 * ChunkSize; x < 4 * ChunkSize; ++x)
            for (int y = 0; y < ChunkSize * 2; ++y)
                assert(regionWorld.getBlock(x, y, z) == streamedWorld.getBlock(x, y, z));

    ChunkManager manager(2);
    const StarterWorldStats starter = manager.initializeStarterWorld(0xC05F05u);
    assert(starter.blocks > 0);
    assert(manager.loadedChunkCount() >= 40);
    const ChunkManagerDebugStats initialDebugStats = manager.debugStats();
    assert(initialDebugStats.activeChunks == manager.loadedChunkCount());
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
    assert(manager.activeDirtyChunkCount() == 0);
    const ChunkManagerDebugStats meshedDebugStats = manager.debugStats();
    assert(meshedDebugStats.dirtyChunks == 0);
    assert(meshedDebugStats.runningMeshJobs == 0);
    assert(meshedDebugStats.queuedMeshJobs == 0);
    assert(meshedDebugStats.completedMeshJobs == 0);

    // An interior edit rebuilds only its owning chunk.
    const BlockId stone = BlockRegistry::Stone;
    assert(manager.setBlock(3, 24, 3, stone));
    assert(manager.activeDirtyChunkCount() == 1);
    assert(manager.scheduleDirtyMeshes(64) == 1);
    manager.waitForMeshingIdle();
    auto interior = manager.takeCompletedMeshResults();
    assert(interior.size() == 1);
    assert(interior.front().buildSucceeded && manager.isResultCurrent(interior.front()));
    assert(manager.markMeshUploaded(interior.front()));

    // A block on X+ and Z- chunk faces dirties the owner and both face neighbours.
    assert(manager.setBlock(15, 24, 0, stone));
    assert(manager.activeDirtyChunkCount() == 3);
    assert(manager.scheduleDirtyMeshes(64) == 3);
    // Change the same boundary immediately. Any result captured before this
    // edit must be rejected by the revision token before GPU upload.
    assert(manager.setBlock(15, 24, 0, BlockRegistry::Dirt));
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
    assert(observedStale || manager.activeDirtyChunkCount() > 0);

    // Drain any revision that changed while the first asynchronous job ran.
    manager.scheduleDirtyMeshes(64);
    manager.waitForMeshingIdle();
    auto finalEdit = manager.takeCompletedMeshResults();
    for (const auto& result : finalEdit) {
        assert(result.buildSucceeded);
        if (manager.isResultCurrent(result))
            assert(manager.markMeshUploaded(result));
    }

    const std::size_t beforeMove = manager.loadedChunkCount();
    manager.updateStreaming({ 12, 0, 12 }, 1, 16);
    const std::size_t cachedAfterMove = manager.cachedChunkCount();
    assert(cachedAfterMove > 0);
    assert(manager.loadedChunkCount() < beforeMove + 40);

    manager.updateStreaming({ 0, 0, 0 }, 1, 16);
    // The edit was cached with the chunk and must survive an unload/reload.
    assert(manager.getBlock(15, 24, 0) == BlockRegistry::Dirt);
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

    std::cout << "ChunkManager smoke passed: initialMeshes=" << uploaded << " activeChunks=" << manager.loadedChunkCount()
              << " cachedChunks=" << manager.cachedChunkCount() << " workers=" << manager.workerCount() << '\n';
    return 0;
}

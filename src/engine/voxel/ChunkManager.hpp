#pragma once

#include "StarterWorld.hpp"

#include <condition_variable>
#include <cstddef>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <vector>

namespace Engine::Voxel {

struct ChunkMeshBuildResult {
    Int3 coordinate{};
    std::uint64_t revisionToken = 0;
    std::uint64_t worldGeneration = 0;
    VoxelMeshData mesh;
    bool buildSucceeded = true;
};

struct ChunkManagerDebugStats {
    std::size_t activeChunks = 0;
    std::size_t cachedChunks = 0;
    std::size_t activeBlocks = 0;
    std::size_t dirtyChunks = 0;
    std::size_t queuedMeshJobs = 0;
    std::size_t completedMeshJobs = 0;
    std::size_t runningMeshJobs = 0;
    std::size_t inFlightMeshJobs = 0;
    std::size_t workerCount = 0;
};

struct ChunkStreamingStats {
    std::size_t generatedColumns = 0;
    std::size_t restoredChunks = 0;
    std::size_t cachedChunks = 0;
};

// Owns active world chunks, an in-memory cache for streamed-out chunk data,
// dirty mesh scheduling and a CPU-only asynchronous greedy-meshing pool.
// Vulkan objects are deliberately not owned here: all GPU creation/replacement
// remains on the render thread in Renderer.
class ChunkManager {
   public:
    explicit ChunkManager(std::size_t workerCount = 0);
    ~ChunkManager();
    void shutdown();

    ChunkManager(const ChunkManager&) = delete;
    ChunkManager& operator=(const ChunkManager&) = delete;

    StarterWorldStats initializeStarterWorld(std::uint32_t seed = 0xC05F05u);

    ChunkStreamingStats updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns = 2);
    std::size_t scheduleDirtyMeshes(std::size_t maxJobs = 8);
    void waitForMeshingIdle();
    std::vector<ChunkMeshBuildResult> takeCompletedMeshResults();

    bool isResultCurrent(const ChunkMeshBuildResult& result) const;
    bool markMeshUploaded(const ChunkMeshBuildResult& result);

    bool setBlock(int worldX, int worldY, int worldZ, BlockId id);
    BlockId getBlock(int worldX, int worldY, int worldZ) const;

    std::vector<Int3> loadedChunkCoordinates() const;
    bool isChunkRenderable(Int3 coord) const;
    std::size_t loadedChunkCount() const;
    std::size_t cachedChunkCount() const;
    std::size_t activeDirtyChunkCount() const;
    ChunkManagerDebugStats debugStats() const;
    std::size_t workerCount() const noexcept { return workers.size(); }

   private:
    struct MeshJob {
        VoxelChunkSnapshot snapshot;
        std::shared_ptr<const BlockRegistry> registry;
        std::uint64_t worldGeneration = 0;
    };

    struct InFlightMesh {
        std::uint64_t worldGeneration = 0;
        std::uint64_t revisionToken = 0;
    };

    void workerLoop();

    mutable std::mutex worldMutex;
    VoxelWorld world;
    std::unordered_map<Int3, VoxelChunk, Int3Hash> cachedChunks;
    std::shared_ptr<const BlockRegistry> blockRegistry;
    OverworldConfig worldConfig{};
    int activeRenderRadius = 2;
    Int3 streamCenter{};
    bool initialized = false;
    std::uint64_t worldGeneration = 0;

    mutable std::mutex jobsMutex;
    std::condition_variable jobsCv;
    std::condition_variable idleCv;
    std::deque<MeshJob> jobs;
    std::deque<ChunkMeshBuildResult> completed;
    std::unordered_map<Int3, InFlightMesh, Int3Hash> inFlight;
    std::vector<std::thread> workers;
    bool stopping = false;
    bool shutDown = false;
    std::size_t activeWorkers = 0;
};

}  // namespace Engine::Voxel

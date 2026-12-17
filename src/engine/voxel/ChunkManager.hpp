#pragma once

#include "StarterWorld.hpp"

#include <condition_variable>
#include <deque>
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
    std::vector<Int3> unloadedChunks;  // Moved to the cache by this call.
};

// Owns the loaded chunks, an in-memory cache of unloaded ones and a pool of
// greedy-meshing threads. GPU resources belong to the renderer.
//
// Lock order: worldMutex before jobsMutex. Workers only ever take jobsMutex.
class ChunkManager {
   public:
    // A worker count of zero picks one based on the hardware.
    explicit ChunkManager(std::size_t workerCount = 0);
    ~ChunkManager();

    ChunkManager(const ChunkManager&) = delete;
    ChunkManager& operator=(const ChunkManager&) = delete;

    // Replaces the whole world. Meshes built for the previous one are rejected.
    StarterWorldStats initializeStarterWorld(std::uint32_t seed = kDefaultWorldSeed);

    ChunkStreamingStats updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns = 2);

    std::size_t scheduleDirtyMeshes(std::size_t maxJobs = 8);
    void waitForMeshingIdle();
    std::vector<ChunkMeshBuildResult> takeCompletedMeshResults();
    // False if the chunk changed or was unloaded after the mesh was built.
    bool isResultCurrent(const ChunkMeshBuildResult& result) const;
    // Marks the chunk clean. Returns false, and leaves it dirty, for a stale result.
    bool markMeshUploaded(const ChunkMeshBuildResult& result);

    bool setBlock(int x, int y, int z, BlockId id);
    BlockId getBlock(int x, int y, int z) const;
    bool isSolidBlock(int x, int y, int z) const;
    // True if the chunk is within the render radius of the last streaming update.
    bool isChunkRenderable(Int3 coord) const;

    ChunkManagerDebugStats debugStats() const;
    std::size_t workerCount() const noexcept { return workers.size(); }

   private:
    struct MeshJob {
        VoxelChunkSnapshot snapshot;
        std::uint64_t worldGeneration = 0;
    };
    struct InFlightMesh {
        std::uint64_t worldGeneration = 0;
        std::uint64_t revisionToken = 0;
        friend bool operator==(const InFlightMesh&, const InFlightMesh&) = default;
    };

    void workerLoop();
    void restoreColumn(int x, int z, ChunkStreamingStats& stats);
    bool hasTerrain(int x, int z) const;

    mutable std::mutex worldMutex;
    VoxelWorld world;
    std::unordered_map<Int3, VoxelChunk, Int3Hash> cachedChunks;
    OverworldConfig worldConfig{};
    Int3 streamCenter{};
    int renderRadius = 2;
    bool initialized = false;
    std::uint64_t worldGeneration = 0;

    mutable std::mutex jobsMutex;
    std::condition_variable jobsCv;
    std::condition_variable idleCv;
    std::deque<MeshJob> jobs;
    std::vector<ChunkMeshBuildResult> completed;
    std::unordered_map<Int3, InFlightMesh, Int3Hash> inFlight;
    std::size_t activeWorkers = 0;
    bool stopping = false;

    std::vector<std::thread> workers;
};

}  // namespace Engine::Voxel

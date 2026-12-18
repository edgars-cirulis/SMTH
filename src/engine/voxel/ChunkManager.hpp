#pragma once

#include "StarterWorld.hpp"
#include "WorldSave.hpp"

#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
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
    // Saved edits are applied on top of each column as it is generated.
    StarterWorldStats initializeStarterWorld(std::uint32_t seed = kDefaultWorldSeed, WorldEdits savedEdits = {});

    ChunkStreamingStats updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns = 2);

    // Chunks changed by setBlock go to the front of the queue and are not held
    // back by maxJobs, so an edit shows up even while terrain is still loading.
    std::size_t scheduleDirtyMeshes(std::size_t maxJobs = 8);
    void waitForMeshingIdle();
    std::vector<ChunkMeshBuildResult> takeCompletedMeshResults();
    // False if the chunk changed or was unloaded after the mesh was built.
    bool isResultCurrent(const ChunkMeshBuildResult& result) const;
    // Marks the chunk clean. Returns false, and leaves it dirty, for a stale result.
    bool markMeshUploaded(const ChunkMeshBuildResult& result);

    // Changes a block and remembers it as an edit to be saved.
    bool setBlock(int x, int y, int z, BlockId id);
    BlockId getBlock(int x, int y, int z) const;
    bool isSolidBlock(int x, int y, int z) const;
    // Packed sky and block light (see packLight), or kUnknownLight where nothing is loaded.
    std::uint8_t getLight(int x, int y, int z) const;
    // The highest section the terrain of the column was generated with, or WorldMinChunkY - 1 for a
    // column that was not generated. Sections that only edits made do not count.
    int terrainTopChunk(int x, int z) const;
    // True if the chunk is within the render radius of the last streaming update.
    bool isChunkRenderable(Int3 coord) const;
    // The terrain settings of the world; fixed once the world is created.
    const OverworldConfig& overworldConfig() const noexcept { return worldConfig; }

    // Everything changed with setBlock, including what was loaded.
    WorldEdits edits() const;
    // Increases with every successful setBlock.
    std::uint64_t editCount() const;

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
    // Returns true if the column got sections back from the cache.
    bool restoreColumn(int x, int z, ChunkStreamingStats& stats);
    bool hasTerrain(int x, int z) const;
    void recordTerrainTop(int x, int z, int chunkY);
    void applyEdits(int x, int z);

    mutable std::mutex worldMutex;
    VoxelWorld world;
    std::unordered_map<Int3, VoxelChunk, Int3Hash> cachedChunks;
    std::unordered_map<std::uint64_t, int> terrainTops;  // By column; see terrainTopChunk.
    OverworldConfig worldConfig{};
    WorldEdits changes;
    std::uint64_t changeCount = 0;
    std::unordered_set<Int3, Int3Hash> editedChunks;  // Not yet re-meshed after an edit.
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

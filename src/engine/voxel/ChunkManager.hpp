#pragma once

#include "StarterWorld.hpp"
#include "WorldSave.hpp"

#include <chrono>
#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <string>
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
    std::size_t pendingColumns = 0;
    std::size_t workerCount = 0;
};

struct ChunkStreamingStats {
    std::size_t generatedColumns = 0;
    std::size_t restoredChunks = 0;
    std::size_t pendingColumns = 0;
    std::size_t failedColumns = 0;
    std::vector<Int3> unloadedChunks;
};

class ChunkManager {
   public:
    explicit ChunkManager(std::size_t workerCount = 0);
    ~ChunkManager();

    ChunkManager(const ChunkManager&) = delete;
    ChunkManager& operator=(const ChunkManager&) = delete;

    StarterWorldStats initializeStarterWorld(std::uint32_t seed = kDefaultWorldSeed, WorldEdits savedEdits = {});

    ChunkStreamingStats updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns = 2);
    ChunkStreamingStats loadAround(Int3 centerChunk, int renderRadius);

    std::size_t scheduleDirtyMeshes(std::size_t maxJobs = 8);
    std::size_t outstandingMeshJobs() const;
    void waitForMeshingIdle();
    std::vector<ChunkMeshBuildResult> takeCompletedMeshResults(std::size_t maxResults = std::numeric_limits<std::size_t>::max());
    bool isResultCurrent(const ChunkMeshBuildResult& result) const;
    bool markMeshUploaded(const ChunkMeshBuildResult& result);

    enum class LightUpdate { Now, Later };
    bool setBlock(int x, int y, int z, BlockId id, LightUpdate lightUpdate = LightUpdate::Now);
    void updateLight();
    bool isColumnLoaded(int chunkX, int chunkZ) const;
    BlockId getBlock(int x, int y, int z) const;
    BlockId getBlockOr(int x, int y, int z, BlockId missing) const;
    std::vector<Int3> takeChanges();
    bool isSolidBlock(int x, int y, int z) const;
    std::uint8_t getLight(int x, int y, int z) const;
    struct StreamArea {
        Int3 center{};
        int radius = 0;
        bool contains(Int3 coord) const noexcept
        {
            return coord.x >= center.x - radius && coord.x <= center.x + radius && coord.z >= center.z - radius &&
                   coord.z <= center.z + radius;
        }
    };
    StreamArea streamArea() const;
    bool isChunkRenderable(Int3 coord) const;
    const OverworldConfig& overworldConfig() const noexcept { return worldConfig; }

    WorldEdits edits() const;
    struct EncodedEdits {
        std::uint64_t editCount = 0;
        std::string data;
    };
    EncodedEdits encodeEdits(std::uint32_t seed, const std::optional<PlayerState>& player = std::nullopt) const;
    std::uint64_t editCount() const;

    ChunkManagerDebugStats debugStats() const;
    std::size_t workerCount() const noexcept { return workers.size(); }

   private:
    struct MeshJob {
        VoxelChunkSnapshot snapshot;
        std::uint64_t worldGeneration = 0;
    };
    struct GenerationJob {
        int x = 0;
        int z = 0;
        OverworldConfig config;
        std::uint64_t worldGeneration = 0;
    };
    struct GeneratedColumn {
        int x = 0;
        int z = 0;
        std::uint64_t worldGeneration = 0;
        std::vector<std::pair<Int3, VoxelChunk>> chunks;
        bool buildSucceeded = true;
    };
    struct InFlightMesh {
        std::uint64_t worldGeneration = 0;
        std::uint64_t revisionToken = 0;
        friend bool operator==(const InFlightMesh&, const InFlightMesh&) = default;
    };

    void workerLoop();
    void generate(const GenerationJob& job);
    bool integrateColumn(GeneratedColumn& column);
    void dropDistantColumnJobs();
    void evictCachedColumns();
    bool restoreColumn(int x, int z, ChunkStreamingStats& stats);
    bool hasTerrain(int x, int z) const;
    void applyEdits(int x, int z);
    void markEdited(Int3 centre);
    void relightEdits(const std::vector<Int3>& edits);

    mutable std::mutex worldMutex;
    VoxelWorld world;
    std::unordered_map<Int3, VoxelChunk, Int3Hash> cachedChunks;
    std::unordered_set<std::uint64_t> cachedColumns;
    std::deque<std::uint64_t> cachedColumnOrder;
    OverworldConfig worldConfig{};
    WorldEdits changes;
    std::uint64_t changeCount = 0;
    std::unordered_set<Int3, Int3Hash> editedChunks;
    std::unordered_set<Int3, Int3Hash> directlyEditedChunks;
    std::vector<Int3> unlitEdits;
    std::vector<Int3> changeLog;
    std::unordered_set<std::uint64_t> pendingColumns;
    std::unordered_map<std::uint64_t, std::chrono::steady_clock::time_point> generationRetryAfter;
    Int3 streamCenter{};
    int renderRadius = 2;
    bool streamingSettled = false;
    bool areaChanged = true;
    std::vector<std::pair<int, int>> columnOrder;
    int columnOrderRadius = -1;
    bool initialized = false;
    std::uint64_t worldGeneration = 0;

    mutable std::mutex jobsMutex;
    std::condition_variable jobsCv;
    std::condition_variable idleCv;
    std::deque<MeshJob> jobs;
    std::deque<GenerationJob> generationJobs;
    std::deque<GeneratedColumn> generatedColumns;
    std::size_t activeGenerations = 0;
    std::vector<ChunkMeshBuildResult> completed;
    std::unordered_map<Int3, InFlightMesh, Int3Hash> inFlight;
    std::size_t activeWorkers = 0;
    bool stopping = false;
    bool preferGenerationJobs = true;

    std::vector<std::thread> workers;
};
}

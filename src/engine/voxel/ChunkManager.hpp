#pragma once

#include "BlockShape.hpp"
#include "StarterWorld.hpp"
#include "WorldStorage.hpp"

#include <array>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <limits>
#include <mutex>
#include <span>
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
    std::size_t pendingLightColumns = 0;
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

    void setStorage(WorldStorage* target) noexcept { storage = target; }
    StarterWorldStats initializeStarterWorld(std::uint32_t seed = kDefaultWorldSeed);
    StarterWorldStats initializeStarterWorld(const OverworldConfig& base);
    void closeWorld();
    void remeshAll();

    ChunkStreamingStats updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns = 2);
    ChunkStreamingStats loadAround(Int3 centerChunk, int renderRadius);

    std::size_t scheduleDirtyMeshes(std::size_t maxJobs = 8);
    std::size_t outstandingMeshJobs() const;
    void waitForMeshingIdle();
    std::vector<ChunkMeshBuildResult> takeCompletedMeshResults(std::size_t maxResults = std::numeric_limits<std::size_t>::max());
    bool isResultCurrent(const ChunkMeshBuildResult& result) const;
    bool markMeshUploaded(const ChunkMeshBuildResult& result);

    void setAsyncLighting(bool enabled);
    std::size_t pendingLightColumns() const;
    void waitForLightingIdle();

    enum class LightUpdate { Now, Later };
    bool setBlock(int x, int y, int z, BlockId id, LightUpdate lightUpdate = LightUpdate::Now);
    bool setBlocks(std::span<const PlacedBlock> blocks,
                   LightUpdate lightUpdate = LightUpdate::Now,
                   std::vector<BlockChange>* changes = nullptr);
    void updateLight();
    bool isColumnLoaded(int chunkX, int chunkZ) const;
    bool columnHasGap(int chunkX, int chunkZ) const;
    template <class Visit>
    auto read(Visit&& visit) const
    {
        std::lock_guard lock(worldMutex);
        BlockView blocks(world);
        return visit(blocks);
    }

    BlockId getBlock(int x, int y, int z) const;
    BlockId getBlockOr(int x, int y, int z, BlockId missing) const;
    std::vector<Int3> takeChanges();
    bool isSolidBlock(int x, int y, int z) const;
    BoxList blockBoxes(int x, int y, int z, BoxKind kind) const;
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
    std::size_t unmeshedWithin(int radius) const;
    bool isChunkRenderable(Int3 coord) const;
    const OverworldConfig& overworldConfig() const noexcept { return worldConfig; }

    std::size_t saveModifiedColumns(std::size_t maxColumns = std::numeric_limits<std::size_t>::max());
    std::size_t unsavedColumns() const;
    std::uint64_t editCount() const;

    struct WorldDigest {
        std::size_t chunks = 0;
        std::uint64_t blocks = 0;
        std::uint64_t light = 0;
        friend bool operator==(const WorldDigest&, const WorldDigest&) = default;
    };
    WorldDigest digest() const;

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
        bool fromStorage = false;
        bool repaired = false;
        std::vector<Int3> active;
    };
    struct LightEntry {
        int x = 0;
        int z = 0;
        std::uint32_t attempts = 0;
        bool running = false;
    };
    struct LightJob {
        int x = 0;
        int z = 0;
        std::uint64_t worldGeneration = 0;
        std::uint64_t epoch = 0;
        std::vector<std::pair<Int3, VoxelChunk>> chunks;
    };
    struct LightChange {
        Int3 coordinate{};
        bool created = false;
        std::array<std::uint8_t, ChunkBlockCount> light{};
    };
    struct LightOutput {
        std::vector<LightChange> changes;
        bool failed = false;
    };
    struct InFlightMesh {
        std::uint64_t worldGeneration = 0;
        std::uint64_t revisionToken = 0;
        friend bool operator==(const InFlightMesh&, const InFlightMesh&) = default;
    };

    void dropWorld();
    void workerLoop();
    void generate(const GenerationJob& job);
    bool integrateColumn(GeneratedColumn& column);
    void dropDistantColumnJobs();
    void evictCachedColumns();
    bool restoreColumn(int x, int z, ChunkStreamingStats& stats);
    bool hasTerrain(int x, int z) const;
    bool columnBroken(int x, int z) const;
    void restoreSavedStarterColumns();
    void wakeCells(const std::vector<Int3>& cells);
    void trackActiveCell(Int3 position);
    bool storeColumn(int x, int z);
    void markEdited(Int3 centre);
    void relightEdits(const std::vector<Int3>& edits);
    static LightOutput computeLight(LightJob& job);
    void lightColumnLater(int x, int z);
    void startLightJobs(std::size_t maxStarts);
    LightJob makeLightJob(int x, int z);
    void applyLight(const LightOutput& output);
    void finishLightJob(LightJob& job, LightOutput& output);
    void removeLightEntry(std::size_t index);
    void dropLightColumn(int x, int z);
    void touchColumn(int x, int z);
    bool lightJobIsStale(const LightJob& job) const;
    bool lightBlocks(int chunkX, int chunkZ) const;
    void relightDeferredEdits();
    void resetLighting();

    mutable std::mutex worldMutex;
    VoxelWorld world;
    VoxelWorld::ChunkMap cachedChunks;
    std::unordered_set<std::uint64_t> cachedColumns;
    std::deque<std::uint64_t> cachedColumnOrder;
    OverworldConfig worldConfig{};
    WorldStorage* storage = nullptr;
    std::unordered_set<std::uint64_t> dirtyColumns;
    std::unordered_map<std::uint64_t, std::unordered_set<Int3, Int3Hash>> activeCells;
    std::uint64_t changeCount = 0;
    std::unordered_set<Int3, Int3Hash> editedChunks;
    std::unordered_set<Int3, Int3Hash> directlyEditedChunks;
    std::vector<Int3> unlitEdits;
    std::vector<Int3> deferredEdits;
    std::deque<LightEntry> lightQueue;
    std::unordered_set<std::uint64_t> lightPendingColumns;
    std::unordered_map<std::uint64_t, int> lightBlocked;
    std::unordered_map<std::uint64_t, std::uint64_t> columnTouched;
    std::uint64_t touchCounter = 0;
    std::size_t runningLightJobs = 0;
    std::uint64_t finishedLightJobs = 0;
    bool asyncLighting = true;
    std::condition_variable lightCv;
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
    std::deque<LightJob> lightJobs;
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

#include "ChunkManager.hpp"

#include "Blocks.hpp"
#include "GreedyMesher.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace Engine::Voxel {

namespace {
constexpr std::size_t kMaxWorkers = 8;
// Chunks stay loaded a little beyond the render radius so that walking back and
// forth across a chunk border does not unload and reload them.
constexpr int kUnloadMargin = 2;
}  // namespace

ChunkManager::ChunkManager(std::size_t workerCount)
{
    if (workerCount == 0) {
        const unsigned int hardware = std::thread::hardware_concurrency();
        workerCount = hardware > 1 ? hardware - 1 : 1;
    }
    workerCount = std::clamp<std::size_t>(workerCount, 1, kMaxWorkers);
    workers.reserve(workerCount);
    for (std::size_t i = 0; i < workerCount; ++i)
        workers.emplace_back([this] { workerLoop(); });
}

ChunkManager::~ChunkManager()
{
    {
        std::lock_guard lock(jobsMutex);
        stopping = true;
        jobs.clear();
    }
    jobsCv.notify_all();
    for (std::thread& worker : workers)
        worker.join();
}

StarterWorldStats ChunkManager::initializeStarterWorld(std::uint32_t seed)
{
    std::lock_guard worldLock(worldMutex);
    {
        std::lock_guard jobsLock(jobsMutex);
        ++worldGeneration;  // Also rejects meshes that are being built right now.
        jobs.clear();
        completed.clear();
        inFlight.clear();
    }
    idleCv.notify_all();

    world.clear();
    cachedChunks.clear();
    worldConfig = { .seed = seed };
    const StarterWorldStats stats = buildStarterWorld(world, worldConfig);
    initialized = true;
    return stats;
}

// Every cached section of the column, including edits above the terrain.
void ChunkManager::restoreColumn(int x, int z, ChunkStreamingStats& stats)
{
    for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y) {
        const Int3 coord{ x, y, z };
        if (world.findChunk(coord))
            continue;
        const auto cached = cachedChunks.find(coord);
        if (cached == cachedChunks.end())
            continue;
        if (world.insertChunk(coord, std::move(cached->second)))
            ++stats.restoredChunks;
        cachedChunks.erase(cached);
    }
}

bool ChunkManager::hasTerrain(int x, int z) const
{
    for (int y = TerrainMinChunkY; y <= TerrainMaxChunkY; ++y)
        if (!world.findChunk({ x, y, z }))
            return false;
    return true;
}

ChunkStreamingStats ChunkManager::updateStreaming(Int3 centerChunk, int radius, std::size_t maxGeneratedColumns)
{
    ChunkStreamingStats stats{};
    std::lock_guard lock(worldMutex);
    if (!initialized)
        return stats;

    const int minChunk = floorDiv(-WorldBorderBlocks, ChunkSize);
    const int maxChunk = floorDiv(WorldBorderBlocks, ChunkSize);
    renderRadius = std::clamp(radius, 1, 32);
    streamCenter = { std::clamp(centerChunk.x, minChunk, maxChunk), 0, std::clamp(centerChunk.z, minChunk, maxChunk) };

    for (int z = std::max(streamCenter.z - renderRadius, minChunk); z <= std::min(streamCenter.z + renderRadius, maxChunk); ++z) {
        for (int x = std::max(streamCenter.x - renderRadius, minChunk); x <= std::min(streamCenter.x + renderRadius, maxChunk); ++x) {
            restoreColumn(x, z, stats);
            if (stats.generatedColumns >= maxGeneratedColumns || hasTerrain(x, z))
                continue;
            generateColumn(world, worldConfig, x, z);
            ++stats.generatedColumns;
        }
    }

    // The cache is never evicted: it is the only copy of edited chunks.
    const int keepRadius = renderRadius + kUnloadMargin;
    for (const auto& [coord, chunk] : world.allChunks())
        if (std::abs(coord.x - streamCenter.x) > keepRadius || std::abs(coord.z - streamCenter.z) > keepRadius)
            stats.unloadedChunks.push_back(coord);
    for (const Int3& coord : stats.unloadedChunks)
        if (auto chunk = world.extractChunk(coord))
            cachedChunks.insert_or_assign(coord, std::move(*chunk));
    return stats;
}

std::size_t ChunkManager::scheduleDirtyMeshes(std::size_t maxJobs)
{
    std::lock_guard worldLock(worldMutex);
    std::vector<Int3> dirty;
    for (const auto& [coord, chunk] : world.allChunks())
        if (chunk.dirtyMesh())
            dirty.push_back(coord);
    std::sort(dirty.begin(), dirty.end(), chunkOrder);

    std::size_t scheduled = 0;
    {
        std::lock_guard jobsLock(jobsMutex);
        for (const Int3& coord : dirty) {
            if (scheduled >= maxJobs)
                break;
            const InFlightMesh mesh{ worldGeneration, world.meshRevisionToken(coord) };
            const auto flight = inFlight.find(coord);
            if (flight != inFlight.end() && flight->second == mesh)
                continue;
            jobs.push_back({ world.snapshotChunk(coord), worldGeneration });
            inFlight.insert_or_assign(coord, mesh);
            ++scheduled;
        }
    }
    jobsCv.notify_all();
    return scheduled;
}

void ChunkManager::waitForMeshingIdle()
{
    std::unique_lock lock(jobsMutex);
    idleCv.wait(lock, [this] { return jobs.empty() && activeWorkers == 0; });
}

std::vector<ChunkMeshBuildResult> ChunkManager::takeCompletedMeshResults()
{
    std::lock_guard lock(jobsMutex);
    for (const ChunkMeshBuildResult& result : completed) {
        const auto flight = inFlight.find(result.coordinate);
        if (flight != inFlight.end() && flight->second == InFlightMesh{ result.worldGeneration, result.revisionToken })
            inFlight.erase(flight);
    }
    return std::exchange(completed, {});
}

bool ChunkManager::isResultCurrent(const ChunkMeshBuildResult& result) const
{
    std::lock_guard lock(worldMutex);
    return result.worldGeneration == worldGeneration && world.findChunk(result.coordinate) != nullptr &&
           world.meshRevisionToken(result.coordinate) == result.revisionToken;
}

bool ChunkManager::markMeshUploaded(const ChunkMeshBuildResult& result)
{
    std::lock_guard lock(worldMutex);
    return result.worldGeneration == worldGeneration && world.markChunkMeshClean(result.coordinate, result.revisionToken);
}

bool ChunkManager::setBlock(int x, int y, int z, BlockId id)
{
    std::lock_guard lock(worldMutex);
    return initialized && isRegisteredBlock(id) && world.setBlock(x, y, z, id);
}

BlockId ChunkManager::getBlock(int x, int y, int z) const
{
    std::lock_guard lock(worldMutex);
    return world.getBlock(x, y, z);
}

bool ChunkManager::isSolidBlock(int x, int y, int z) const
{
    return blockDefinition(getBlock(x, y, z)).solid;
}

bool ChunkManager::isChunkRenderable(Int3 coord) const
{
    std::lock_guard lock(worldMutex);
    return std::abs(coord.x - streamCenter.x) <= renderRadius && std::abs(coord.z - streamCenter.z) <= renderRadius;
}

ChunkManagerDebugStats ChunkManager::debugStats() const
{
    ChunkManagerDebugStats stats{};
    std::lock_guard worldLock(worldMutex);
    stats.activeChunks = world.chunkCount();
    stats.cachedChunks = cachedChunks.size();
    stats.activeBlocks = world.blockCount();
    for (const auto& [coord, chunk] : world.allChunks())
        stats.dirtyChunks += chunk.dirtyMesh();

    std::lock_guard jobsLock(jobsMutex);
    stats.queuedMeshJobs = jobs.size();
    stats.completedMeshJobs = completed.size();
    stats.runningMeshJobs = activeWorkers;
    stats.inFlightMeshJobs = inFlight.size();
    stats.workerCount = workers.size();
    return stats;
}

void ChunkManager::workerLoop()
{
    for (;;) {
        MeshJob job{};
        {
            std::unique_lock lock(jobsMutex);
            jobsCv.wait(lock, [this] { return stopping || !jobs.empty(); });
            if (stopping)
                return;
            job = std::move(jobs.front());
            jobs.pop_front();
            ++activeWorkers;
        }

        ChunkMeshBuildResult result{ job.snapshot.coordinate, job.snapshot.revisionToken, job.worldGeneration, {}, true };
        try {
            result.mesh = GreedyMesher::build(job.snapshot);
        } catch (...) {
            // Exceptions must not leave the thread. The chunk stays dirty and
            // is scheduled again.
            result.buildSucceeded = false;
        }

        {
            std::lock_guard lock(jobsMutex);
            completed.push_back(std::move(result));
            --activeWorkers;
        }
        idleCv.notify_all();
    }
}

}  // namespace Engine::Voxel

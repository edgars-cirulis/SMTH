#include "ChunkManager.hpp"

#include "GreedyMesher.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>
#include <utility>

namespace Engine::Voxel {

ChunkManager::ChunkManager(std::size_t workerCount)
{
    if (workerCount == 0) {
        const unsigned int hardware = std::thread::hardware_concurrency();
        workerCount = hardware > 1 ? static_cast<std::size_t>(hardware - 1) : 1u;
    }
    workerCount = std::clamp<std::size_t>(workerCount, 1, 8);
    workers.reserve(workerCount);
    for (std::size_t i = 0; i < workerCount; ++i)
        workers.emplace_back([this] { workerLoop(); });
}

ChunkManager::~ChunkManager()
{
    shutdown();
}

void ChunkManager::shutdown()
{
    {
        std::lock_guard lock(jobsMutex);
        if (shutDown)
            return;
        stopping = true;
    }
    jobsCv.notify_all();
    for (std::thread& worker : workers)
        if (worker.joinable())
            worker.join();
    workers.clear();
    {
        std::lock_guard lock(jobsMutex);
        jobs.clear();
        completed.clear();
        inFlight.clear();
        shutDown = true;
    }
}

StarterWorldStats ChunkManager::initializeStarterWorld(std::uint32_t seed)
{
    std::lock_guard worldLock(worldMutex);
    {
        // Lock order is always worldMutex -> jobsMutex. Workers only take
        // jobsMutex, so a world reset cannot race with scheduling or make a
        // completed mesh from the previous world look current by coincidence.
        std::lock_guard jobsLock(jobsMutex);
        if (stopping || shutDown)
            throw std::logic_error("Cannot initialize a ChunkManager after shutdown has started");
        ++worldGeneration;
        if (worldGeneration == 0)
            ++worldGeneration;
        jobs.clear();       // Cancel work that has not started yet.
        completed.clear();  // In-progress old jobs are rejected by generation.
        inFlight.clear();
        idleCv.notify_all();
    }

    initialized = false;
    world.clear();
    cachedChunks.clear();
    worldConfig = {};
    worldConfig.seed = seed;
    worldConfig.minChunkX = -2;
    worldConfig.maxChunkX = 2;
    worldConfig.minChunkZ = -2;
    worldConfig.maxChunkZ = 2;
    worldConfig.baseHeight = 8;
    worldConfig.heightVariation = 6;
    worldConfig.generateTrees = true;
    blockRegistry = std::make_shared<BlockRegistry>(BlockRegistry::makeDefault());
    const StarterWorldStats stats = StarterWorldBuilder::build(world, *blockRegistry, seed);
    initialized = true;
    return stats;
}

ChunkStreamingStats ChunkManager::updateStreaming(Int3 centerChunk, int renderRadius, std::size_t maxGeneratedColumns)
{
    ChunkStreamingStats stats{};
    std::lock_guard lock(worldMutex);
    if (!initialized || !blockRegistry)
        return stats;

    activeRenderRadius = std::clamp(renderRadius, 1, 32);
    streamCenter = centerChunk;
    const int radius = activeRenderRadius;
    const int keepRadius = radius + 2;  // hysteresis prevents edge thrashing while crossing chunk seams.

    for (int z = centerChunk.z - radius; z <= centerChunk.z + radius; ++z) {
        for (int x = centerChunk.x - radius; x <= centerChunk.x + radius; ++x) {
            const Int3 c0{ x, 0, z };
            const Int3 c1{ x, 1, z };
            if (world.findChunk(c0) && world.findChunk(c1))
                continue;

            for (const Int3 coord : { c0, c1 }) {
                auto cached = cachedChunks.find(coord);
                if (cached == cachedChunks.end())
                    continue;
                if (world.findChunk(coord)) {
                    cachedChunks.erase(cached);
                    continue;
                }
                VoxelChunk data = std::move(cached->second);
                cachedChunks.erase(cached);
                if (world.insertChunk(coord, std::move(data)))
                    ++stats.restoredChunks;
            }
            if (world.findChunk(c0) && world.findChunk(c1))
                continue;
            if (!world.findChunk(c0) && stats.generatedColumns >= maxGeneratedColumns)
                continue;

            if (!world.findChunk(c0)) {
                const WorldGenerationStats generated = WorldGenerator::generateChunk(world, *blockRegistry, worldConfig, c0);
                if (generated.chunksCreated > 0 || generated.blocksWritten > 0)
                    ++stats.generatedColumns;
            }
            if (!world.findChunk(c1))
                world.ensureChunk(c1);
        }
    }

    // Move active chunks outside the hysteresis radius into the CPU cache. Their
    // GPU meshes are removed by Renderer when it sees they are no longer active.
    const std::vector<Int3> coordinates = world.chunkCoordinates();
    for (const Int3 coord : coordinates) {
        const int dx = std::abs(coord.x - centerChunk.x);
        const int dz = std::abs(coord.z - centerChunk.z);
        if (dx <= keepRadius && dz <= keepRadius)
            continue;
        auto extracted = world.extractChunk(coord);
        if (extracted) {
            cachedChunks.insert_or_assign(coord, std::move(*extracted));
            ++stats.cachedChunks;
        }
    }

    return stats;
}

std::size_t ChunkManager::scheduleDirtyMeshes(std::size_t maxJobs)
{
    if (maxJobs == 0)
        return 0;

    std::size_t scheduled = 0;
    std::lock_guard worldLock(worldMutex);
    if (!initialized || !blockRegistry)
        return 0;

    std::lock_guard jobsLock(jobsMutex);
    if (stopping || shutDown)
        return 0;
    const std::uint64_t scheduledWorldGeneration = worldGeneration;

    for (const Int3 coord : world.chunkCoordinates()) {
        if (scheduled >= maxJobs)
            break;
        const VoxelChunk* chunk = world.findChunk(coord);
        if (!chunk || !chunk->dirtyMesh())
            continue;

        VoxelChunkSnapshot snapshot = world.snapshotChunk(coord);
        {
            const auto flight = inFlight.find(coord);
            if (flight != inFlight.end() && flight->second.worldGeneration == scheduledWorldGeneration &&
                flight->second.revisionToken == snapshot.revisionToken)
                continue;
            MeshJob job{ std::move(snapshot), blockRegistry, scheduledWorldGeneration };
            inFlight.insert_or_assign(coord, InFlightMesh{ scheduledWorldGeneration, job.snapshot.revisionToken });
            try {
                jobs.emplace_back(std::move(job));
            } catch (...) {
                inFlight.erase(coord);
                throw;
            }
        }
        ++scheduled;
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
    std::vector<ChunkMeshBuildResult> result;
    std::lock_guard lock(jobsMutex);
    result.reserve(completed.size());
    while (!completed.empty()) {
        ChunkMeshBuildResult item = std::move(completed.front());
        completed.pop_front();
        const auto flight = inFlight.find(item.coordinate);
        if (flight != inFlight.end() && flight->second.worldGeneration == item.worldGeneration &&
            flight->second.revisionToken == item.revisionToken)
            inFlight.erase(flight);
        result.push_back(std::move(item));
    }
    return result;
}

bool ChunkManager::isResultCurrent(const ChunkMeshBuildResult& result) const
{
    std::lock_guard lock(worldMutex);
    return result.worldGeneration == worldGeneration && world.meshRevisionToken(result.coordinate) == result.revisionToken &&
           world.findChunk(result.coordinate) != nullptr;
}

bool ChunkManager::markMeshUploaded(const ChunkMeshBuildResult& result)
{
    std::lock_guard lock(worldMutex);
    return result.worldGeneration == worldGeneration && world.markChunkMeshClean(result.coordinate, result.revisionToken);
}

bool ChunkManager::setBlock(int worldX, int worldY, int worldZ, BlockId id)
{
    std::lock_guard lock(worldMutex);
    if (!initialized || !blockRegistry)
        return false;
    if (id != Air && blockRegistry->get(id).id != id)
        return false;  // Reject unregistered IDs instead of meshing them as Air.
    return world.setBlock(worldX, worldY, worldZ, id);
}

BlockId ChunkManager::getBlock(int worldX, int worldY, int worldZ) const
{
    std::lock_guard lock(worldMutex);
    return world.getBlock(worldX, worldY, worldZ);
}

std::vector<Int3> ChunkManager::loadedChunkCoordinates() const
{
    std::lock_guard lock(worldMutex);
    return world.chunkCoordinates();
}

bool ChunkManager::isChunkRenderable(Int3 coord) const
{
    std::lock_guard lock(worldMutex);
    const int dx = std::abs(coord.x - streamCenter.x);
    const int dz = std::abs(coord.z - streamCenter.z);
    return dx <= activeRenderRadius && dz <= activeRenderRadius;
}

std::size_t ChunkManager::loadedChunkCount() const
{
    std::lock_guard lock(worldMutex);
    return world.chunkCount();
}

std::size_t ChunkManager::cachedChunkCount() const
{
    std::lock_guard lock(worldMutex);
    return cachedChunks.size();
}

std::size_t ChunkManager::activeDirtyChunkCount() const
{
    std::lock_guard lock(worldMutex);
    std::size_t count = 0;
    for (const Int3 coord : world.chunkCoordinates()) {
        const VoxelChunk* chunk = world.findChunk(coord);
        count += chunk && chunk->dirtyMesh();
    }
    return count;
}

ChunkManagerDebugStats ChunkManager::debugStats() const
{
    ChunkManagerDebugStats stats{};
    {
        // Match the scheduling lock order (world -> jobs) so the overlay can
        // safely inspect streaming and worker counters while jobs are active.
        std::lock_guard worldLock(worldMutex);
        stats.activeChunks = world.chunkCount();
        stats.cachedChunks = cachedChunks.size();
        stats.activeBlocks = world.blockCount();
        for (const Int3 coord : world.chunkCoordinates()) {
            const VoxelChunk* chunk = world.findChunk(coord);
            stats.dirtyChunks += chunk && chunk->dirtyMesh();
        }
        std::lock_guard jobsLock(jobsMutex);
        stats.queuedMeshJobs = jobs.size();
        stats.completedMeshJobs = completed.size();
        stats.runningMeshJobs = activeWorkers;
        stats.inFlightMeshJobs = inFlight.size();
        stats.workerCount = workers.size();
    }
    return stats;
}

void ChunkManager::workerLoop()
{
    for (;;) {
        MeshJob job{};
        {
            std::unique_lock lock(jobsMutex);
            jobsCv.wait(lock, [this] { return stopping || !jobs.empty(); });
            if (stopping && jobs.empty())
                return;

            job = std::move(jobs.front());
            jobs.pop_front();
            ++activeWorkers;
        }

        ChunkMeshBuildResult result{};
        result.coordinate = job.snapshot.coordinate;
        result.revisionToken = job.snapshot.revisionToken;
        result.worldGeneration = job.worldGeneration;
        try {
            result.mesh = GreedyMesher::build(job.snapshot, *job.registry);
        } catch (...) {
            // Worker failures do not cross the thread boundary. The owner
            // thread sees a failed result and the dirty chunk can be retried.
            result.buildSucceeded = false;
        }

        {
            std::lock_guard lock(jobsMutex);
            try {
                completed.push_back(std::move(result));
            } catch (...) {
                // A failed completion allocation must not leave this revision
                // permanently marked in-flight.
                const auto pending = inFlight.find(job.snapshot.coordinate);
                if (pending != inFlight.end() && pending->second.worldGeneration == job.worldGeneration &&
                    pending->second.revisionToken == job.snapshot.revisionToken)
                    inFlight.erase(pending);
            }
            --activeWorkers;
        }
        idleCv.notify_all();
    }
}

}  // namespace Engine::Voxel

#include "ChunkManager.hpp"

#include "Blocks.hpp"
#include "GreedyMesher.hpp"
#include "Lighting.hpp"

#include <algorithm>
#include <cstdlib>
#include <utility>

namespace Engine::Voxel {

namespace {
constexpr std::size_t kMaxWorkers = 8;
// Chunks stay loaded a little beyond the render radius so that walking back and
// forth across a chunk border does not unload and reload them.
constexpr int kUnloadMargin = 2;

// Sections of a column are kept without gaps, so that the sky light of an edit
// high above the terrain reaches the ground through real sections.
void fillColumnUpTo(VoxelWorld& world, int x, int y, int z)
{
    const int columnX = floorDiv(x, ChunkSize);
    const int columnZ = floorDiv(z, ChunkSize);
    for (int cy = floorDiv(y, ChunkSize) - 1; cy >= WorldMinChunkY; --cy) {
        if (world.findChunk({ columnX, cy, columnZ }))
            break;
        world.ensureChunk({ columnX, cy, columnZ });
    }
}

std::uint64_t columnKey(int x, int z) noexcept
{
    return (static_cast<std::uint64_t>(static_cast<std::uint32_t>(x)) << 32) | static_cast<std::uint32_t>(z);
}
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

StarterWorldStats ChunkManager::initializeStarterWorld(std::uint32_t seed, WorldEdits savedEdits)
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
    editedChunks.clear();
    terrainTops.clear();
    const StarterPlan plan = planStarterWorld({ .seed = seed });
    worldConfig = plan.config;
    const StarterWorldStats stats = buildStarterWorld(world, plan);
    for (const Int3& coord : world.chunkCoordinates())
        recordTerrainTop(coord.x, coord.z, coord.y);
    changes = std::move(savedEdits);
    changeCount = 0;
    // The starting columns exist already; the rest get theirs when generated.
    for (const auto& [column, blocks] : changes.columns())
        if (hasTerrain(column.x, column.z))
            applyEdits(column.x, column.z);
    Lighting::lightAll(world);
    initialized = true;
    return stats;
}

// Every cached section of the column, including edits above the terrain.
bool ChunkManager::restoreColumn(int x, int z, ChunkStreamingStats& stats)
{
    bool restored = false;
    for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y) {
        const Int3 coord{ x, y, z };
        if (world.findChunk(coord))
            continue;
        const auto cached = cachedChunks.find(coord);
        if (cached == cachedChunks.end())
            continue;
        if (world.insertChunk(coord, std::move(cached->second))) {
            ++stats.restoredChunks;
            restored = true;
        }
        cachedChunks.erase(cached);
    }
    return restored;
}

void ChunkManager::applyEdits(int x, int z)
{
    if (const WorldEdits::Column* column = changes.column(x, z)) {
        for (const auto& [position, id] : *column) {
            if (id != Air)
                fillColumnUpTo(world, position.x, position.y, position.z);
            world.setBlock(position.x, position.y, position.z, id);
        }
    }
}

// The generator makes the bottom section of a column with the rest of it, never alone.
bool ChunkManager::hasTerrain(int x, int z) const
{
    return world.findChunk({ x, TerrainMinChunkY, z }) != nullptr;
}

void ChunkManager::recordTerrainTop(int x, int z, int chunkY)
{
    int& top = terrainTops.try_emplace(columnKey(x, z), WorldMinChunkY - 1).first->second;
    top = std::max(top, chunkY);
}

int ChunkManager::terrainTopChunk(int x, int z) const
{
    std::lock_guard lock(worldMutex);
    const auto found = terrainTops.find(columnKey(x, z));
    return found == terrainTops.end() ? WorldMinChunkY - 1 : found->second;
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
            if (restoreColumn(x, z, stats))
                Lighting::lightColumn(world, x, z);
            if (stats.generatedColumns >= maxGeneratedColumns || hasTerrain(x, z))
                continue;
            generateColumn(world, worldConfig, x, z);
            for (int y = WorldMaxChunkY; y >= TerrainMinChunkY; --y) {
                if (world.findChunk({ x, y, z })) {
                    recordTerrainTop(x, z, y);
                    break;
                }
            }
            applyEdits(x, z);
            Lighting::lightColumn(world, x, z);
            ++stats.generatedColumns;
        }
    }

    // The cache is never evicted, so returning to an area does not regenerate it.
    const int keepRadius = renderRadius + kUnloadMargin;
    for (const auto& [coord, chunk] : world.allChunks())
        if (std::abs(coord.x - streamCenter.x) > keepRadius || std::abs(coord.z - streamCenter.z) > keepRadius)
            stats.unloadedChunks.push_back(coord);
    for (const Int3& coord : stats.unloadedChunks) {
        editedChunks.erase(coord);
        if (auto chunk = world.extractChunk(coord))
            cachedChunks.insert_or_assign(coord, std::move(*chunk));
    }
    return stats;
}

std::size_t ChunkManager::scheduleDirtyMeshes(std::size_t maxJobs)
{
    std::lock_guard worldLock(worldMutex);
    std::vector<Int3> edited;
    std::vector<Int3> dirty;
    for (const auto& [coord, chunk] : world.allChunks())
        if (chunk.dirtyMesh())
            (editedChunks.contains(coord) ? edited : dirty).push_back(coord);
    std::sort(edited.begin(), edited.end(), chunkOrder);
    std::sort(dirty.begin(), dirty.end(), chunkOrder);

    std::size_t scheduled = 0;
    {
        std::lock_guard jobsLock(jobsMutex);
        const auto enqueue = [&](const Int3& coord, bool urgent) {
            const InFlightMesh mesh{ worldGeneration, world.meshRevisionToken(coord) };
            const auto flight = inFlight.find(coord);
            if (flight != inFlight.end() && flight->second == mesh)
                return;
            MeshJob job{ world.snapshotChunk(coord), worldGeneration };
            if (urgent)
                jobs.push_front(std::move(job));
            else
                jobs.push_back(std::move(job));
            inFlight.insert_or_assign(coord, mesh);
            ++scheduled;
        };
        for (const Int3& coord : edited)
            enqueue(coord, true);
        for (const Int3& coord : dirty) {
            if (scheduled >= maxJobs)
                break;
            enqueue(coord, false);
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
    if (result.worldGeneration != worldGeneration || !world.markChunkMeshClean(result.coordinate, result.revisionToken))
        return false;
    editedChunks.erase(result.coordinate);
    return true;
}

bool ChunkManager::setBlock(int x, int y, int z, BlockId id)
{
    std::lock_guard lock(worldMutex);
    if (!initialized || !isRegisteredBlock(id))
        return false;
    if (id != Air)
        fillColumnUpTo(world, x, y, z);
    if (!world.setBlock(x, y, z, id))
        return false;
    changes.set({ x, y, z }, id);
    ++changeCount;

    // Every loaded chunk within one block meshes this one.
    const auto markEdited = [&](Int3 centre) {
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    const Int3 coord{ centre.x + dx, centre.y + dy, centre.z + dz };
                    if (world.findChunk(coord))
                        editedChunks.insert(coord);
                }
            }
        }
    };
    markEdited({ floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) });
    // Breaking a roof or placing a lamp changes the light in sections that are
    // further away. They are re-meshed at once too, so the light follows the edit.
    for (const Int3& coord : Lighting::updateAfterEdit(world, x, y, z))
        markEdited(coord);
    return true;
}

WorldEdits ChunkManager::edits() const
{
    std::lock_guard lock(worldMutex);
    return changes;
}

std::uint64_t ChunkManager::editCount() const
{
    std::lock_guard lock(worldMutex);
    return changeCount;
}

BlockId ChunkManager::getBlock(int x, int y, int z) const
{
    std::lock_guard lock(worldMutex);
    return world.getBlock(x, y, z);
}

std::uint8_t ChunkManager::getLight(int x, int y, int z) const
{
    std::lock_guard lock(worldMutex);
    return world.getLight(x, y, z);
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

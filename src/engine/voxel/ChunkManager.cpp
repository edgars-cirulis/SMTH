#include "ChunkManager.hpp"

#include "Blocks.hpp"
#include "GreedyMesher.hpp"
#include "Lighting.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <limits>
#include <optional>
#include <utility>

namespace Engine::Voxel {

namespace {
constexpr std::size_t kMaxWorkers = 8;
// Chunks stay loaded a little beyond the render radius so that walking back and
// forth across a chunk border does not unload and reload them.
constexpr int kUnloadMargin = 2;
// One call of updateStreaming adds finished columns to the world for about this long. Adding a column
// copies its sections and lights it, which is the part of terrain loading that cannot run on a worker.
constexpr std::chrono::milliseconds kIntegrationBudget{ 4 };
constexpr std::chrono::seconds kGenerationRetryDelay{ 2 };
// Cache complete columns (not individual sections) so restoration can never mix old and regenerated sections.
constexpr std::size_t kMaxCachedColumns = 128;

// The column offsets within the radius, nearest first, so that the ground under the player and what
// they look at arrives before the edge of the view distance.
std::vector<std::pair<int, int>> nearestFirst(int radius)
{
    std::vector<std::pair<int, int>> offsets;
    offsets.reserve(static_cast<std::size_t>((2 * radius + 1) * (2 * radius + 1)));
    for (int dz = -radius; dz <= radius; ++dz)
        for (int dx = -radius; dx <= radius; ++dx)
            offsets.emplace_back(dx, dz);
    std::stable_sort(offsets.begin(), offsets.end(), [](const auto& a, const auto& b) {
        return a.first * a.first + a.second * a.second < b.first * b.first + b.second * b.second;
    });
    return offsets;
}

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
        generationJobs.clear();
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
        ++worldGeneration;  // Also rejects meshes and columns that are being built right now.
        jobs.clear();
        generationJobs.clear();
        generatedColumns.clear();
        completed.clear();
        inFlight.clear();
        preferGenerationJobs = true;
    }
    idleCv.notify_all();

    world.clear();
    cachedChunks.clear();
    cachedColumns.clear();
    cachedColumnOrder.clear();
    editedChunks.clear();
    directlyEditedChunks.clear();
    unlitEdits.clear();
    pendingColumns.clear();
    generationRetryAfter.clear();
    streamingSettled = false;
    areaChanged = true;
    const StarterPlan plan = planStarterWorld({ .seed = seed });
    worldConfig = plan.config;
    const StarterWorldStats stats = buildStarterWorld(world, plan);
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
    const std::uint64_t key = columnKey(x, z);
    if (cachedColumns.erase(key) == 0)
        return false;
    std::erase(cachedColumnOrder, key);
    bool restored = false;
    for (int y = WorldMinChunkY; y <= WorldMaxChunkY; ++y) {
        const Int3 coord{ x, y, z };
        if (world.findChunk(coord)) {
            // A newer active chunk supersedes any stale copy left in the cache.
            cachedChunks.erase(coord);
            continue;
        }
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

void ChunkManager::evictCachedColumns()
{
    // Remove oldest cached columns as whole units. Saved block edits are held separately in `changes`,
    // so an evicted generated column can be deterministically regenerated and its edits replayed.
    while (cachedColumns.size() > kMaxCachedColumns && !cachedColumnOrder.empty()) {
        const std::uint64_t oldest = cachedColumnOrder.front();
        cachedColumnOrder.pop_front();
        if (cachedColumns.erase(oldest) == 0)
            continue;  // It was restored after it was queued for eviction.
        std::erase_if(cachedChunks, [oldest](const auto& entry) { return columnKey(entry.first.x, entry.first.z) == oldest; });
    }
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

bool ChunkManager::integrateColumn(GeneratedColumn& column)
{
    if (column.worldGeneration != worldGeneration)
        return false;  // Made for a world that does not exist any more.
    pendingColumns.erase(columnKey(column.x, column.z));
    // The player may have moved on while the column was made.
    const int keepRadius = renderRadius + kUnloadMargin;
    if (std::abs(column.x - streamCenter.x) > keepRadius || std::abs(column.z - streamCenter.z) > keepRadius)
        return false;

    bool inserted = false;
    for (auto& [coord, chunk] : column.chunks)
        inserted |= world.insertChunk(coord, std::move(chunk));
    if (!inserted)
        return false;
    applyEdits(column.x, column.z);
    Lighting::lightColumn(world, column.x, column.z);
    return true;
}

void ChunkManager::dropDistantColumnJobs()
{
    std::lock_guard lock(jobsMutex);
    std::erase_if(generationJobs, [this](const GenerationJob& job) {
        if (std::abs(job.x - streamCenter.x) <= renderRadius && std::abs(job.z - streamCenter.z) <= renderRadius)
            return false;
        pendingColumns.erase(columnKey(job.x, job.z));
        return true;
    });
    std::erase_if(generationRetryAfter, [this](const auto& entry) {
        const int x = static_cast<std::int32_t>(entry.first >> 32u);
        const int z = static_cast<std::int32_t>(entry.first & 0xffffffffu);
        return std::abs(x - streamCenter.x) > renderRadius || std::abs(z - streamCenter.z) > renderRadius;
    });
}

ChunkStreamingStats ChunkManager::updateStreaming(Int3 centerChunk, int radius, std::size_t maxGeneratedColumns)
{
    ChunkStreamingStats stats{};
    std::lock_guard lock(worldMutex);
    if (!initialized)
        return stats;

    const int minChunk = floorDiv(-WorldBorderBlocks, ChunkSize);
    const int maxChunk = floorDiv(WorldBorderBlocks, ChunkSize);
    const int newRadius = std::clamp(radius, 1, 32);
    const Int3 newCenter{ std::clamp(centerChunk.x, minChunk, maxChunk), 0, std::clamp(centerChunk.z, minChunk, maxChunk) };
    if (newRadius != renderRadius || newCenter.x != streamCenter.x || newCenter.z != streamCenter.z) {
        renderRadius = newRadius;
        streamCenter = newCenter;
        streamingSettled = false;
        areaChanged = true;
        dropDistantColumnJobs();
    }

    // Add the columns the workers have finished since the last call.
    const auto started = std::chrono::steady_clock::now();
    while (stats.generatedColumns < maxGeneratedColumns) {
        GeneratedColumn column;
        {
            std::lock_guard jobsLock(jobsMutex);
            if (generatedColumns.empty())
                break;
            column = std::move(generatedColumns.front());
            generatedColumns.pop_front();
        }
        if (!column.buildSucceeded || column.chunks.empty()) {
            if (column.worldGeneration == worldGeneration) {
                const std::uint64_t key = columnKey(column.x, column.z);
                pendingColumns.erase(key);
                const bool stillNeeded =
                    std::abs(column.x - streamCenter.x) <= renderRadius && std::abs(column.z - streamCenter.z) <= renderRadius;
                if (stillNeeded) {
                    generationRetryAfter.insert_or_assign(key, std::chrono::steady_clock::now() + kGenerationRetryDelay);
                    ++stats.failedColumns;
                }
            }
            continue;
        }
        if (integrateColumn(column)) {
            ++stats.generatedColumns;
            streamingSettled = false;
        }
        if (std::chrono::steady_clock::now() - started >= kIntegrationBudget)
            break;
    }

    if (!streamingSettled) {
        if (columnOrderRadius != renderRadius) {
            columnOrder = nearestFirst(renderRadius);
            columnOrderRadius = renderRadius;
        }
        // Enough columns are queued to keep every worker busy; more would only be out of date sooner.
        const std::size_t maxPending = std::max<std::size_t>(8, workers.size() * 4);
        std::vector<GenerationJob> queued;
        bool complete = true;
        bool restoredColumnThisCall = false;
        for (const auto& [dx, dz] : columnOrder) {
            const int x = streamCenter.x + dx;
            const int z = streamCenter.z + dz;
            if (x < minChunk || x > maxChunk || z < minChunk || z > maxChunk)
                continue;
            const std::uint64_t key = columnKey(x, z);
            if (cachedColumns.contains(key)) {
                generationRetryAfter.erase(key);
                // Restoring and relighting a column can be expensive. Process at most one cached column
                // per update and share the 4 ms integration budget with generated-column integration.
                if (restoredColumnThisCall || std::chrono::steady_clock::now() - started >= kIntegrationBudget) {
                    complete = false;
                    continue;  // Do not queue generation for data that is still in the cache.
                }
                if (restoreColumn(x, z, stats)) {
                    Lighting::lightColumn(world, x, z);
                    restoredColumnThisCall = true;
                }
            }
            if (hasTerrain(x, z))
                continue;
            complete = false;
            const auto retry = generationRetryAfter.find(key);
            if (retry != generationRetryAfter.end()) {
                if (std::chrono::steady_clock::now() < retry->second)
                    continue;
                generationRetryAfter.erase(retry);
            }
            if (maxGeneratedColumns == 0 || pendingColumns.size() >= maxPending || pendingColumns.contains(key))
                continue;
            pendingColumns.insert(columnKey(x, z));
            queued.push_back({ x, z, worldConfig, worldGeneration });
        }
        if (!queued.empty()) {
            {
                std::lock_guard jobsLock(jobsMutex);
                for (GenerationJob& job : queued)
                    generationJobs.push_back(std::move(job));
            }
            jobsCv.notify_all();
        }
        streamingSettled = complete && maxGeneratedColumns != 0;
    }

    if (areaChanged) {
        areaChanged = false;
        // Keep a bounded cache of whole columns so recent backtracking is cheap without unbounded memory growth.
        const int keepRadius = renderRadius + kUnloadMargin;
        for (const auto& [coord, chunk] : world.allChunks())
            if (std::abs(coord.x - streamCenter.x) > keepRadius || std::abs(coord.z - streamCenter.z) > keepRadius)
                stats.unloadedChunks.push_back(coord);
        for (const Int3& coord : stats.unloadedChunks) {
            editedChunks.erase(coord);
            directlyEditedChunks.erase(coord);
            if (auto chunk = world.extractChunk(coord)) {
                cachedChunks.insert_or_assign(coord, std::move(*chunk));
                const std::uint64_t key = columnKey(coord.x, coord.z);
                if (cachedColumns.insert(key).second)
                    cachedColumnOrder.push_back(key);
            }
        }
        evictCachedColumns();
    }
    stats.pendingColumns = pendingColumns.size();
    return stats;
}

ChunkStreamingStats ChunkManager::loadAround(Int3 centerChunk, int radius)
{
    ChunkStreamingStats total{};
    for (;;) {
        ChunkStreamingStats step = updateStreaming(centerChunk, radius, std::numeric_limits<std::size_t>::max());
        total.generatedColumns += step.generatedColumns;
        total.restoredChunks += step.restoredChunks;
        total.unloadedChunks.insert(total.unloadedChunks.end(), step.unloadedChunks.begin(), step.unloadedChunks.end());
        total.pendingColumns = step.pendingColumns;
        if (step.pendingColumns == 0)
            return total;
        std::unique_lock lock(jobsMutex);
        idleCv.wait(lock, [this] { return !generatedColumns.empty() || (generationJobs.empty() && activeGenerations == 0); });
    }
}

std::size_t ChunkManager::scheduleDirtyMeshes(std::size_t maxJobs)
{
    if (maxJobs == 0)
        return 0;

    struct Candidate {
        Int3 coordinate{};
        InFlightMesh revision{};
    };

    std::vector<MeshJob> urgentJobs;
    std::vector<MeshJob> normalJobs;

    {
        std::lock_guard worldLock(worldMutex);
        const std::size_t candidateCapacity = std::min(maxJobs, world.chunkCount());
        urgentJobs.reserve(candidateCapacity);
        normalJobs.reserve(candidateCapacity);
        std::unordered_map<Int3, InFlightMesh, Int3Hash> activeFlights;
        {
            // Take a small snapshot of in-flight revisions, then let workers run while we copy chunk snapshots.
            std::lock_guard jobsLock(jobsMutex);
            activeFlights = inFlight;
        }

        std::vector<Candidate> direct;
        std::vector<Candidate> edited;
        std::vector<Candidate> dirty;
        for (const auto& [coord, chunk] : world.allChunks()) {
            if (!chunk.dirtyMesh())
                continue;
            const InFlightMesh revision{ worldGeneration, world.meshRevisionToken(coord) };
            const auto flight = activeFlights.find(coord);
            if (flight != activeFlights.end() && flight->second == revision)
                continue;
            if (directlyEditedChunks.contains(coord))
                direct.push_back({ coord, revision });
            else if (editedChunks.contains(coord))
                edited.push_back({ coord, revision });
            else
                dirty.push_back({ coord, revision });
        }
        const auto order = [](const Candidate& a, const Candidate& b) { return chunkOrder(a.coordinate, b.coordinate); };
        // Only the nearest maxJobs candidates in each priority class can be selected. Partial sorting
        // avoids sorting the entire dirty-chunk population every frame when the queue is large.
        const auto sortBest = [&](std::vector<Candidate>& candidates) {
            const std::size_t count = std::min(maxJobs, candidates.size());
            if (count != 0)
                std::partial_sort(candidates.begin(), candidates.begin() + static_cast<std::ptrdiff_t>(count), candidates.end(), order);
        };
        sortBest(direct);
        sortBest(edited);
        sortBest(dirty);

        // The directly edited chunk wins first, even with maxJobs=1; this keeps interaction responsive.
        std::vector<Candidate> selected;
        selected.reserve(std::min(maxJobs, direct.size() + edited.size() + dirty.size()));
        const auto append = [&](const std::vector<Candidate>& source) {
            for (const Candidate& candidate : source) {
                if (selected.size() >= maxJobs)
                    break;
                selected.push_back(candidate);
            }
        };
        append(direct);
        append(edited);
        append(dirty);

        for (const Candidate& candidate : selected) {
            MeshJob job{ world.snapshotChunk(candidate.coordinate), candidate.revision.worldGeneration };
            if (directlyEditedChunks.contains(candidate.coordinate) || editedChunks.contains(candidate.coordinate))
                urgentJobs.push_back(std::move(job));
            else
                normalJobs.push_back(std::move(job));
        }

        if (!urgentJobs.empty() || !normalJobs.empty()) {
            std::lock_guard jobsLock(jobsMutex);
            // Revalidate the revision before reserving it. Only this method schedules meshes, but completed
            // results may have been collected while the snapshots were copied.
            for (const MeshJob& job : urgentJobs)
                inFlight.insert_or_assign(job.snapshot.coordinate, InFlightMesh{ job.worldGeneration, job.snapshot.revisionToken });
            for (const MeshJob& job : normalJobs)
                inFlight.insert_or_assign(job.snapshot.coordinate, InFlightMesh{ job.worldGeneration, job.snapshot.revisionToken });
            // Preserve deterministic priority order: push urgent jobs in reverse because push_front reverses it.
            for (auto it = urgentJobs.rbegin(); it != urgentJobs.rend(); ++it)
                jobs.push_front(std::move(*it));
            for (MeshJob& job : normalJobs)
                jobs.push_back(std::move(job));
        }
    }

    const std::size_t scheduled = urgentJobs.size() + normalJobs.size();
    if (scheduled != 0)
        jobsCv.notify_all();
    return scheduled;
}

void ChunkManager::waitForMeshingIdle()
{
    std::unique_lock lock(jobsMutex);
    idleCv.wait(lock, [this] { return jobs.empty() && activeWorkers == 0; });
}

std::vector<ChunkMeshBuildResult> ChunkManager::takeCompletedMeshResults(std::size_t maxResults)
{
    std::lock_guard lock(jobsMutex);
    const std::size_t count = std::min(maxResults, completed.size());
    std::vector<ChunkMeshBuildResult> results;
    results.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        ChunkMeshBuildResult& result = completed[i];
        const auto flight = inFlight.find(result.coordinate);
        if (flight != inFlight.end() && flight->second == InFlightMesh{ result.worldGeneration, result.revisionToken })
            inFlight.erase(flight);
        results.push_back(std::move(result));
    }
    completed.erase(completed.begin(), completed.begin() + static_cast<std::ptrdiff_t>(count));
    return results;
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
    directlyEditedChunks.erase(result.coordinate);
    return true;
}

bool ChunkManager::setBlock(int x, int y, int z, BlockId id, LightUpdate lightUpdate)
{
    std::lock_guard lock(worldMutex);
    // Checked first: filling the column below a block above the world would leave empty sections behind.
    if (!initialized || !isRegisteredBlock(id) || !isInsideWorld(x, y, z))
        return false;
    // A column that is not loaded has no terrain yet: a block set there would stop its terrain from ever being generated.
    if (!hasTerrain(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize)))
        return false;
    if (id != Air)
        fillColumnUpTo(world, x, y, z);
    if (!world.setBlock(x, y, z, id))
        return false;
    changes.set({ x, y, z }, id);
    ++changeCount;

    const Int3 editedChunk{ floorDiv(x, ChunkSize), floorDiv(y, ChunkSize), floorDiv(z, ChunkSize) };
    directlyEditedChunks.insert(editedChunk);
    markEdited(editedChunk);
    if (lightUpdate == LightUpdate::Later)
        unlitEdits.push_back({ x, y, z });
    else
        relightEdits({ { x, y, z } });
    return true;
}

void ChunkManager::updateLight()
{
    std::lock_guard lock(worldMutex);
    if (unlitEdits.empty())
        return;
    std::vector<Int3> edits;
    edits.swap(unlitEdits);
    relightEdits(edits);
}

// Every loaded chunk within one block of the chunk is meshed again.
void ChunkManager::markEdited(Int3 centre)
{
    for (int dy = -1; dy <= 1; ++dy) {
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                const Int3 coord{ centre.x + dx, centre.y + dy, centre.z + dz };
                if (world.findChunk(coord))
                    editedChunks.insert(coord);
            }
        }
    }
}

// Breaking a roof or placing a lamp changes the light in sections that are further away. They are re-meshed at
// once too, so the light follows the edit.
void ChunkManager::relightEdits(const std::vector<Int3>& edits)
{
    // Edits that lie close together are lit in one pass over the rectangle around them; ones far apart, which a
    // single rectangle would make huge, each get their own.
    constexpr int kMaxBatchSpan = 64;
    std::vector<std::vector<Int3>> groups;
    for (const Int3& edit : edits) {
        bool placed = false;
        for (std::vector<Int3>& group : groups) {
            int minX = edit.x;
            int maxX = edit.x;
            int minZ = edit.z;
            int maxZ = edit.z;
            for (const Int3& other : group) {
                minX = std::min(minX, other.x);
                maxX = std::max(maxX, other.x);
                minZ = std::min(minZ, other.z);
                maxZ = std::max(maxZ, other.z);
            }
            if (maxX - minX <= kMaxBatchSpan && maxZ - minZ <= kMaxBatchSpan) {
                group.push_back(edit);
                placed = true;
                break;
            }
        }
        if (!placed)
            groups.push_back({ edit });
    }
    for (const std::vector<Int3>& group : groups) {
        int minX = group.front().x;
        int maxX = minX;
        int minZ = group.front().z;
        int maxZ = minZ;
        for (const Int3& edit : group) {
            minX = std::min(minX, edit.x);
            maxX = std::max(maxX, edit.x);
            minZ = std::min(minZ, edit.z);
            maxZ = std::max(maxZ, edit.z);
        }
        for (const Int3& coord : Lighting::updateAfterEdits(world, minX, minZ, maxX, maxZ))
            markEdited(coord);
    }
}

bool ChunkManager::isColumnLoaded(int chunkX, int chunkZ) const
{
    std::lock_guard lock(worldMutex);
    return hasTerrain(chunkX, chunkZ);
}

WorldEdits ChunkManager::edits() const
{
    std::lock_guard lock(worldMutex);
    return changes;
}

ChunkManager::EncodedEdits ChunkManager::encodeEdits(std::uint32_t seed) const
{
    std::lock_guard lock(worldMutex);
    return { changeCount, encodeWorld(seed, changes) };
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

ChunkManager::StreamArea ChunkManager::streamArea() const
{
    std::lock_guard lock(worldMutex);
    return { streamCenter, renderRadius };
}

bool ChunkManager::isChunkRenderable(Int3 coord) const
{
    return streamArea().contains(coord);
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
    stats.pendingColumns = pendingColumns.size();
    stats.workerCount = workers.size();
    return stats;
}

void ChunkManager::generate(const GenerationJob& job)
{
    GeneratedColumn column{ job.x, job.z, job.worldGeneration, {} };
    try {
        // Made apart from the world, which is in use by the main thread, and moved in afterwards.
        VoxelWorld scratch;
        generateColumn(scratch, job.config, job.x, job.z);
        for (const Int3& coord : scratch.chunkCoordinates())
            if (auto chunk = scratch.extractChunk(coord))
                column.chunks.emplace_back(coord, std::move(*chunk));
    } catch (const std::exception& error) {
        // Keep the worker alive, report the failure, and let the main thread back off before retrying.
        column.buildSucceeded = false;
        logInfo("Terrain generation failed for column ({}, {}): {}", job.x, job.z, error.what());
    } catch (...) {
        column.buildSucceeded = false;
        logInfo("Terrain generation failed for column ({}, {}): unknown exception", job.x, job.z);
    }
    if (column.chunks.empty())
        column.buildSucceeded = false;
    {
        std::lock_guard lock(jobsMutex);
        generatedColumns.push_back(std::move(column));
        --activeGenerations;
    }
    idleCv.notify_all();
}

void ChunkManager::workerLoop()
{
    for (;;) {
        std::optional<GenerationJob> generation;
        MeshJob job{};
        {
            std::unique_lock lock(jobsMutex);
            jobsCv.wait(lock, [this] { return stopping || !generationJobs.empty() || !jobs.empty(); });
            if (stopping)
                return;
            // Prefer generation to reveal new terrain, but alternate when both queues are populated so
            // continuous exploration cannot starve the meshes of chunks that are already loaded.
            if (!generationJobs.empty() && (jobs.empty() || preferGenerationJobs)) {
                generation = std::move(generationJobs.front());
                generationJobs.pop_front();
                ++activeGenerations;
                preferGenerationJobs = false;
            } else if (!jobs.empty()) {
                job = std::move(jobs.front());
                jobs.pop_front();
                ++activeWorkers;
                preferGenerationJobs = true;
            } else {
                generation = std::move(generationJobs.front());
                generationJobs.pop_front();
                ++activeGenerations;
                preferGenerationJobs = false;
            }
        }
        if (generation) {
            generate(*generation);
            continue;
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

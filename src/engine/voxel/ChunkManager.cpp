#include "ChunkManager.hpp"

#include "BlockPlacement.hpp"

#include "Blocks.hpp"
#include "GreedyMesher.hpp"
#include "Lighting.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <exception>
#include <limits>
#include <optional>
#include <utility>

namespace Engine::Voxel {
namespace {
constexpr std::size_t kMaxWorkers = 8;
constexpr int kUnloadMargin = 2;
constexpr std::chrono::milliseconds kIntegrationBudget{ 4 };
constexpr std::chrono::seconds kGenerationRetryDelay{ 2 };
constexpr std::size_t kMaxCachedColumns = 128;
constexpr int kLightConflictSpan = 2;
constexpr std::uint32_t kMaxLightAttempts = 3;
constexpr std::size_t kLightScanLimit = 128;
constexpr std::size_t kLightStartsPerStep = 2;
constexpr std::size_t kAsyncRestoresPerCall = 4;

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

int highestFilledLayer(const std::vector<std::pair<Int3, VoxelChunk>>& chunks)
{
    int highest = WorldMinChunkY - 1;
    for (const auto& [coord, chunk] : chunks)
        if (chunk.nonAirCount() > 0)
            highest = std::max(highest, coord.y);
    return highest;
}

std::vector<int> missingLayers(const std::vector<std::pair<Int3, VoxelChunk>>& chunks)
{
    std::vector<int> missing;
    for (int cy = WorldMinChunkY; cy < highestFilledLayer(chunks); ++cy)
        if (std::none_of(chunks.begin(), chunks.end(), [cy](const auto& entry) { return entry.first.y == cy; }))
            missing.push_back(cy);
    return missing;
}

void adjustBlocked(std::unordered_map<std::uint64_t, int>& blocked, int x, int z, int delta)
{
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const std::uint64_t key = columnKey(x + dx, z + dz);
            const auto found = blocked.find(key);
            const int updated = (found == blocked.end() ? 0 : found->second) + delta;
            if (updated <= 0) {
                if (found != blocked.end())
                    blocked.erase(found);
            } else {
                blocked[key] = updated;
            }
        }
    }
}
}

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
        lightJobs.clear();
    }
    jobsCv.notify_all();
    for (std::thread& worker : workers)
        worker.join();
}

void ChunkManager::dropWorld()
{
    {
        std::lock_guard jobsLock(jobsMutex);
        ++worldGeneration;
        jobs.clear();
        generationJobs.clear();
        lightJobs.clear();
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
    resetLighting();
    changeLog.clear();
    pendingColumns.clear();
    generationRetryAfter.clear();
    streamingSettled = false;
    areaChanged = true;
    changeCount = 0;
    dirtyColumns.clear();
    activeCells.clear();
}

void ChunkManager::remeshAll()
{
    std::lock_guard worldLock(worldMutex);
    for (const Int3 coord : world.chunkCoordinates())
        world.markDirty(coord);
}

void ChunkManager::closeWorld()
{
    {
        std::lock_guard worldLock(worldMutex);
        dropWorld();
        initialized = false;
    }
    std::unique_lock lock(jobsMutex);
    idleCv.wait(lock, [this] { return activeGenerations == 0; });
    generatedColumns.clear();
    storage = nullptr;
}

StarterWorldStats ChunkManager::initializeStarterWorld(std::uint32_t seed)
{
    return initializeStarterWorld(OverworldConfig{ .seed = seed });
}

StarterWorldStats ChunkManager::initializeStarterWorld(const OverworldConfig& base)
{
    std::lock_guard worldLock(worldMutex);
    dropWorld();
    const StarterPlan plan = planStarterWorld(base);
    worldConfig = plan.config;
    const StarterWorldStats stats = buildStarterWorld(world, plan);
    changeCount = 0;
    dirtyColumns.clear();
    activeCells.clear();
    restoreSavedStarterColumns();
    Lighting::lightAll(world);
    initialized = true;
    return stats;
}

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
            cachedChunks.erase(coord);
            continue;
        }
        const auto cached = cachedChunks.find(coord);
        if (cached == cachedChunks.end())
            continue;
        if (world.insertNode(cachedChunks.extract(cached))) {
            ++stats.restoredChunks;
            restored = true;
        }
    }
    return restored;
}

void ChunkManager::evictCachedColumns()
{
    while (cachedColumns.size() > kMaxCachedColumns && !cachedColumnOrder.empty()) {
        const std::uint64_t oldest = cachedColumnOrder.front();
        cachedColumnOrder.pop_front();
        if (cachedColumns.erase(oldest) == 0)
            continue;
        const auto [x, z] = columnAt(oldest);
        for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy)
            cachedChunks.erase({ x, cy, z });
    }
}

void ChunkManager::trackActiveCell(Int3 position)
{
    const std::uint64_t key = columnKey(floorDiv(position.x, ChunkSize), floorDiv(position.z, ChunkSize));
    const BlockId id = world.getBlock(position.x, position.y, position.z);
    if (isWater(id) || blockDefinition(id).affectedByGravity) {
        activeCells[key].insert(position);
        return;
    }
    const auto found = activeCells.find(key);
    if (found == activeCells.end())
        return;
    found->second.erase(position);
    if (found->second.empty())
        activeCells.erase(found);
}

void ChunkManager::wakeCells(const std::vector<Int3>& cells)
{
    for (const Int3& position : cells) {
        const BlockId id = world.getBlock(position.x, position.y, position.z);
        if (!isWater(id) && !blockDefinition(id).affectedByGravity)
            continue;
        trackActiveCell(position);
        changeLog.push_back(position);
    }
}

void ChunkManager::restoreSavedStarterColumns()
{
    if (!storage)
        return;
    std::unordered_set<std::uint64_t> columns;
    for (const auto& [coord, chunk] : world.allChunks())
        columns.insert(columnKey(coord.x, coord.z));
    for (const std::uint64_t key : columns) {
        const auto [x, z] = columnAt(key);
        const std::optional<std::string> saved = storage->readColumn(x, z);
        std::optional<SavedColumn> column;
        if (saved)
            column = decodeColumn(*saved, x, z);
        if (saved && (!column || column->chunks.empty()))
            storage->noteDamaged(x, z);
        if (!column || column->chunks.empty()) {
            dirtyColumns.insert(key);
            continue;
        }
        const std::vector<int> missing = missingLayers(column->chunks);
        for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy)
            if (std::find(missing.begin(), missing.end(), cy) == missing.end())
                world.extractChunk({ x, cy, z });
        for (auto& [coord, chunk] : column->chunks)
            world.insertChunk(coord, chunk);
        if (!missing.empty()) {
            logWarning("Chunk column ({}, {}) was saved with {} missing chunks; restored the original terrain there", x, z, missing.size());
            dirtyColumns.insert(key);
        }
        wakeCells(column->active);
    }
}

bool ChunkManager::storeColumn(int x, int z)
{
    ColumnChunks chunks{};
    bool any = false;
    for (int i = 0; i < kColumnChunkCount; ++i) {
        const Int3 coord{ x, WorldMinChunkY + i, z };
        const VoxelChunk* chunk = world.findChunk(coord);
        if (!chunk) {
            const auto cached = cachedChunks.find(coord);
            if (cached != cachedChunks.end())
                chunk = &cached->second;
        }
        chunks[static_cast<std::size_t>(i)] = chunk;
        any |= chunk != nullptr;
    }
    if (!any)
        return false;
    std::vector<Int3> active;
    if (const auto found = activeCells.find(columnKey(x, z)); found != activeCells.end())
        active.assign(found->second.begin(), found->second.end());
    storage->writeColumn(x, z, encodeColumn(x, z, chunks, active));
    return true;
}

bool ChunkManager::hasTerrain(int x, int z) const
{
    return world.findChunk({ x, TerrainMinChunkY, z }) != nullptr;
}

bool ChunkManager::columnBroken(int x, int z) const
{
    int highest = TerrainMinChunkY - 1;
    for (int y = WorldMaxChunkY; y >= TerrainMinChunkY; --y) {
        const VoxelChunk* chunk = world.findChunk({ x, y, z });
        if (chunk && chunk->nonAirCount() > 0) {
            highest = y;
            break;
        }
    }
    for (int y = TerrainMinChunkY; y < highest; ++y)
        if (!world.findChunk({ x, y, z }))
            return true;
    return false;
}

bool ChunkManager::integrateColumn(GeneratedColumn& column)
{
    if (column.worldGeneration != worldGeneration)
        return false;
    pendingColumns.erase(columnKey(column.x, column.z));
    const int keepRadius = renderRadius + kUnloadMargin;
    if (std::abs(column.x - streamCenter.x) > keepRadius || std::abs(column.z - streamCenter.z) > keepRadius)
        return false;

    const bool wasLoaded = hasTerrain(column.x, column.z);
    bool inserted = false;
    for (auto& [coord, chunk] : column.chunks)
        inserted |= world.insertChunk(coord, std::move(chunk));
    if (!inserted)
        return false;
    if (column.fromStorage)
        wakeCells(column.active);
    if (column.repaired)
        dirtyColumns.insert(columnKey(column.x, column.z));
    if (wasLoaded)
        touchColumn(column.x, column.z);
    lightColumnLater(column.x, column.z);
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
        const auto [x, z] = columnAt(entry.first);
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
                    logWarning("Terrain generation failed for column ({}, {}); retry delayed", column.x, column.z);
                }
            }
            continue;
        }
        if (integrateColumn(column)) {
            ++stats.generatedColumns;
            generationRetryAfter.erase(columnKey(column.x, column.z));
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
        const std::size_t maxPending = std::max<std::size_t>(8, workers.size() * 4);
        std::vector<GenerationJob> queued;
        bool complete = true;
        std::size_t restoredColumnsThisCall = 0;
        const std::size_t maxRestores = asyncLighting ? kAsyncRestoresPerCall : 1;
        for (const auto& [dx, dz] : columnOrder) {
            const int x = streamCenter.x + dx;
            const int z = streamCenter.z + dz;
            if (x < minChunk || x > maxChunk || z < minChunk || z > maxChunk)
                continue;
            const std::uint64_t key = columnKey(x, z);
            if (cachedColumns.contains(key)) {
                generationRetryAfter.erase(key);
                if (restoredColumnsThisCall >= maxRestores || std::chrono::steady_clock::now() - started >= kIntegrationBudget) {
                    complete = false;
                    continue;
                }
                if (restoreColumn(x, z, stats)) {
                    lightColumnLater(x, z);
                    ++restoredColumnsThisCall;
                }
            }
            if (hasTerrain(x, z))
                continue;
            complete = false;
            if (maxGeneratedColumns == 0 || pendingColumns.size() >= maxPending || pendingColumns.contains(key))
                continue;
            const auto retry = generationRetryAfter.find(key);
            if (retry != generationRetryAfter.end()) {
                if (std::chrono::steady_clock::now() < retry->second)
                    continue;
                generationRetryAfter.erase(retry);
            }
            pendingColumns.insert(key);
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
        const int keepRadius = renderRadius + kUnloadMargin;
        for (const auto& [coord, chunk] : world.allChunks())
            if (std::abs(coord.x - streamCenter.x) > keepRadius || std::abs(coord.z - streamCenter.z) > keepRadius)
                stats.unloadedChunks.push_back(coord);
        std::unordered_set<std::uint64_t> droppedColumns;
        for (const Int3& coord : stats.unloadedChunks) {
            editedChunks.erase(coord);
            directlyEditedChunks.erase(coord);
            const std::uint64_t columnId = columnKey(coord.x, coord.z);
            if (droppedColumns.insert(columnId).second) {
                dropLightColumn(coord.x, coord.z);
                if (storage && dirtyColumns.contains(columnId) && storeColumn(coord.x, coord.z))
                    dirtyColumns.erase(columnId);
            }
            if (VoxelWorld::ChunkNode node = world.extractNode(coord); !node.empty()) {
                const auto cached = cachedChunks.insert(std::move(node));
                if (!cached.inserted)
                    cached.position->second = cached.node.mapped();
                if (cachedColumns.insert(columnId).second)
                    cachedColumnOrder.push_back(columnId);
            }
        }
        evictCachedColumns();
    }
    startLightJobs(kLightStartsPerStep);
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
        if (step.pendingColumns == 0) {
            waitForLightingIdle();
            return total;
        }
        std::unique_lock lock(jobsMutex);
        idleCv.wait(lock, [this] { return !generatedColumns.empty() || (generationJobs.empty() && activeGenerations == 0); });
    }
}

std::size_t ChunkManager::scheduleDirtyMeshes(std::size_t maxJobs)
{
    if (maxJobs == 0)
        return 0;

    std::vector<MeshJob> urgent;
    std::vector<MeshJob> normal;
    {
        std::lock_guard worldLock(worldMutex);
        std::vector<Int3> direct;
        std::vector<Int3> edited;
        std::vector<Int3> dirty;
        world.forEachDirtyChunk([&](Int3 coord, const VoxelChunk&) {
            if (lightBlocked.contains(columnKey(coord.x, coord.z)))
                return;
            (directlyEditedChunks.contains(coord) ? direct : editedChunks.contains(coord) ? edited : dirty).push_back(coord);
        });
        const auto distance = [center = streamCenter](Int3 coord) {
            const std::int64_t dx = coord.x - center.x;
            const std::int64_t dz = coord.z - center.z;
            return dx * dx + dz * dz;
        };
        const auto nearerFirst = [&](Int3 a, Int3 b) {
            const std::int64_t da = distance(a);
            const std::int64_t db = distance(b);
            if (da != db)
                return da < db;
            return a.y != b.y ? a.y > b.y : chunkOrder(a, b);
        };

        std::lock_guard jobsLock(jobsMutex);
        const std::size_t keep = maxJobs + inFlight.size();
        for (std::vector<Int3>* list : { &direct, &edited, &dirty }) {
            const auto end = list->begin() + static_cast<std::ptrdiff_t>(std::min(keep, list->size()));
            std::partial_sort(list->begin(), end, list->end(), nearerFirst);
            for (auto coord = list->begin(); coord != end && urgent.size() + normal.size() < maxJobs; ++coord) {
                const InFlightMesh revision{ worldGeneration, world.meshRevisionToken(*coord) };
                const auto flight = inFlight.find(*coord);
                if (flight != inFlight.end() && flight->second == revision)
                    continue;
                (list == &dirty ? normal : urgent).push_back({ world.snapshotChunk(*coord), worldGeneration });
                inFlight.insert_or_assign(*coord, revision);
            }
        }
        jobs.insert(jobs.begin(), urgent.begin(), urgent.end());
        jobs.insert(jobs.end(), normal.begin(), normal.end());
    }

    const std::size_t scheduled = urgent.size() + normal.size();
    if (scheduled != 0)
        jobsCv.notify_all();
    return scheduled;
}

std::size_t ChunkManager::outstandingMeshJobs() const
{
    std::lock_guard lock(jobsMutex);
    return jobs.size() + activeWorkers + completed.size();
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
    const PlacedBlock block{ { x, y, z }, id };
    return setBlocks({ &block, 1 }, lightUpdate);
}

bool ChunkManager::setBlocks(std::span<const PlacedBlock> blocks, LightUpdate lightUpdate, std::vector<BlockChange>* changes)
{
    std::lock_guard lock(worldMutex);
    if (!initialized || blocks.empty())
        return false;
    for (const PlacedBlock& block : blocks) {
        if (!isRegisteredBlock(block.id) || !isInsideWorld(block.cell.x, block.cell.y, block.cell.z) ||
            !hasTerrain(floorDiv(block.cell.x, ChunkSize), floorDiv(block.cell.z, ChunkSize)))
            return false;
    }
    std::vector<Int3> edited;
    const auto change = [&](Int3 cell, BlockId id) {
        const BlockId before = world.getBlock(cell.x, cell.y, cell.z);
        if (!world.setBlock(cell.x, cell.y, cell.z, id))
            return false;
        edited.push_back(cell);
        if (changes)
            changes->push_back({ cell, before, id });
        return true;
    };
    for (const PlacedBlock& block : blocks) {
        if (block.id != Air)
            world.fillColumnBelow(block.cell.x, block.cell.y, block.cell.z);
        change(block.cell, block.id);
    }
    if (edited.empty())
        return false;
    const std::vector<Int3> placed = edited;
    for (const PlacedBlock& block : blocks) {
        for (int above = block.cell.y + 1;
             !canSupportPlant(block.id) && above <= WorldMaxY && isPlant(world.getBlock(block.cell.x, above, block.cell.z)); ++above) {
            if (!change({ block.cell.x, above, block.cell.z }, Air))
                break;
        }
    }
    const auto at = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    std::vector<Int3> removed;
    for (const Int3& cell : placed) {
        for (const Int3& lost : unsupportedAround(cell, at, removed))
            removed.push_back(lost);
    }
    for (const Int3& cell : removed)
        change(cell, Air);
    for (const Int3& position : edited) {
        dirtyColumns.insert(columnKey(floorDiv(position.x, ChunkSize), floorDiv(position.z, ChunkSize)));
        trackActiveCell(position);
        ++changeCount;
        changeLog.push_back(position);
        const Int3 editedChunk{ floorDiv(position.x, ChunkSize), floorDiv(position.y, ChunkSize), floorDiv(position.z, ChunkSize) };
        directlyEditedChunks.insert(editedChunk);
        markEdited(editedChunk);
    }
    bool blockedByLight = false;
    for (const Int3& position : edited) {
        touchColumn(floorDiv(position.x, ChunkSize), floorDiv(position.z, ChunkSize));
        blockedByLight = blockedByLight || lightBlocks(floorDiv(position.x, ChunkSize), floorDiv(position.z, ChunkSize));
    }
    if (lightUpdate == LightUpdate::Later)
        unlitEdits.insert(unlitEdits.end(), edited.begin(), edited.end());
    else if (blockedByLight)
        deferredEdits.insert(deferredEdits.end(), edited.begin(), edited.end());
    else
        relightEdits(edited);
    return true;
}

void ChunkManager::updateLight()
{
    std::lock_guard lock(worldMutex);
    if (unlitEdits.empty())
        return;
    std::vector<Int3> edits;
    edits.swap(unlitEdits);
    std::vector<Int3> ready;
    for (const Int3& edit : edits) {
        if (lightBlocks(floorDiv(edit.x, ChunkSize), floorDiv(edit.z, ChunkSize)))
            deferredEdits.push_back(edit);
        else
            ready.push_back(edit);
    }
    if (!ready.empty())
        relightEdits(ready);
}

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

void ChunkManager::relightEdits(const std::vector<Int3>& edits)
{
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
        for (int z = floorDiv(minZ - MaxLight, ChunkSize); z <= floorDiv(maxZ + MaxLight, ChunkSize); ++z)
            for (int x = floorDiv(minX - MaxLight, ChunkSize); x <= floorDiv(maxX + MaxLight, ChunkSize); ++x)
                touchColumn(x, z);
        const auto unlit = [this](int x, int z) { return lightPendingColumns.contains(columnKey(x, z)); };
        for (const Int3& coord : Lighting::updateAfterEdits(world, group, unlit))
            markEdited(coord);
    }
}

bool ChunkManager::isColumnLoaded(int chunkX, int chunkZ) const
{
    std::lock_guard lock(worldMutex);
    return hasTerrain(chunkX, chunkZ);
}

bool ChunkManager::columnHasGap(int chunkX, int chunkZ) const
{
    std::lock_guard lock(worldMutex);
    return columnBroken(chunkX, chunkZ);
}

std::size_t ChunkManager::saveModifiedColumns(std::size_t maxColumns)
{
    std::lock_guard lock(worldMutex);
    if (!storage)
        return dirtyColumns.size();
    std::size_t saved = 0;
    for (auto it = dirtyColumns.begin(); it != dirtyColumns.end() && saved < maxColumns;) {
        const auto [x, z] = columnAt(*it);
        if (storeColumn(x, z))
            ++saved;
        it = dirtyColumns.erase(it);
    }
    return dirtyColumns.size();
}

std::size_t ChunkManager::unsavedColumns() const
{
    std::lock_guard lock(worldMutex);
    return dirtyColumns.size();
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

BlockId ChunkManager::getBlockOr(int x, int y, int z, BlockId missing) const
{
    std::lock_guard lock(worldMutex);
    if (!hasTerrain(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize)))
        return missing;
    return world.getBlock(x, y, z);
}

std::vector<Int3> ChunkManager::takeChanges()
{
    std::lock_guard lock(worldMutex);
    std::vector<Int3> taken;
    taken.swap(changeLog);
    return taken;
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

BoxList ChunkManager::blockBoxes(int x, int y, int z, BoxKind kind) const
{
    return read([&](BlockView& blocks) { return blocks.boxes(x, y, z, kind); });
}

ChunkManager::StreamArea ChunkManager::streamArea() const
{
    std::lock_guard lock(worldMutex);
    return { streamCenter, renderRadius };
}

std::size_t ChunkManager::unmeshedWithin(int radius) const
{
    std::lock_guard lock(worldMutex);
    const StreamArea around{ streamCenter, radius };
    return world.dirtyChunkCount([&around](Int3 coord) { return around.contains(coord); });
}

bool ChunkManager::isChunkRenderable(Int3 coord) const
{
    return streamArea().contains(coord);
}

ChunkManager::WorldDigest ChunkManager::digest() const
{
    std::lock_guard lock(worldMutex);
    WorldDigest result;
    const auto mix = [](std::uint64_t hash, std::uint64_t value) { return (hash ^ value) * 1099511628211ull; };
    for (const Int3& coord : world.chunkCoordinates()) {
        const VoxelChunk* chunk = std::as_const(world).findChunk(coord);
        ++result.chunks;
        const std::uint64_t position = (static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.x)) << 40) ^
                                       (static_cast<std::uint64_t>(static_cast<std::uint32_t>(coord.y)) << 20) ^
                                       static_cast<std::uint32_t>(coord.z);
        result.blocks = mix(result.blocks, position);
        result.light = mix(result.light, position);
        for (const BlockId block : chunk->data())
            result.blocks = mix(result.blocks, block);
        for (const std::uint8_t value : chunk->lightData())
            result.light = mix(result.light, value);
    }
    return result;
}

ChunkManagerDebugStats ChunkManager::debugStats() const
{
    ChunkManagerDebugStats stats{};
    std::lock_guard worldLock(worldMutex);
    stats.activeChunks = world.chunkCount();
    stats.cachedChunks = cachedChunks.size();
    stats.activeBlocks = world.blockCount();
    stats.dirtyChunks = world.dirtyChunkCount([](Int3) { return true; });

    std::lock_guard jobsLock(jobsMutex);
    stats.queuedMeshJobs = jobs.size();
    stats.completedMeshJobs = completed.size();
    stats.runningMeshJobs = activeWorkers;
    stats.inFlightMeshJobs = inFlight.size();
    stats.pendingColumns = pendingColumns.size();
    stats.pendingLightColumns = lightQueue.size();
    stats.workerCount = workers.size();
    return stats;
}

void ChunkManager::setAsyncLighting(bool enabled)
{
    waitForLightingIdle();
    std::lock_guard lock(worldMutex);
    asyncLighting = enabled;
}

std::size_t ChunkManager::pendingLightColumns() const
{
    std::lock_guard lock(worldMutex);
    return lightQueue.size();
}

void ChunkManager::waitForLightingIdle()
{
    std::unique_lock lock(worldMutex);
    for (;;) {
        startLightJobs(kLightStartsPerStep);
        if (lightQueue.empty())
            break;
        lightCv.wait(lock, [this, seen = finishedLightJobs] { return finishedLightJobs != seen; });
    }
    relightDeferredEdits();
}

void ChunkManager::resetLighting()
{
    lightQueue.clear();
    lightPendingColumns.clear();
    lightBlocked.clear();
    columnTouched.clear();
    deferredEdits.clear();
    runningLightJobs = 0;
}

bool ChunkManager::lightBlocks(int chunkX, int chunkZ) const
{
    return lightBlocked.contains(columnKey(chunkX, chunkZ));
}

void ChunkManager::touchColumn(int x, int z)
{
    if (runningLightJobs != 0)
        columnTouched[columnKey(x, z)] = ++touchCounter;
}

bool ChunkManager::lightJobIsStale(const LightJob& job) const
{
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const auto touched = columnTouched.find(columnKey(job.x + dx, job.z + dz));
            if (touched != columnTouched.end() && touched->second > job.epoch)
                return true;
        }
    }
    return false;
}

void ChunkManager::lightColumnLater(int x, int z)
{
    if (!asyncLighting) {
        Lighting::lightColumn(world, x, z);
        return;
    }
    for (const LightEntry& entry : lightQueue) {
        if (entry.x == x && entry.z == z) {
            if (entry.running)
                touchColumn(x, z);
            return;
        }
    }
    lightQueue.push_back({ x, z, 0, false });
    lightPendingColumns.insert(columnKey(x, z));
    adjustBlocked(lightBlocked, x, z, 1);
}

void ChunkManager::removeLightEntry(std::size_t index)
{
    const LightEntry entry = lightQueue[index];
    lightQueue.erase(lightQueue.begin() + static_cast<std::ptrdiff_t>(index));
    lightPendingColumns.erase(columnKey(entry.x, entry.z));
    adjustBlocked(lightBlocked, entry.x, entry.z, -1);
    if (lightQueue.empty())
        columnTouched.clear();
}

void ChunkManager::dropLightColumn(int x, int z)
{
    for (std::size_t i = 0; i < lightQueue.size(); ++i) {
        if (lightQueue[i].x == x && lightQueue[i].z == z) {
            if (!lightQueue[i].running)
                removeLightEntry(i);
            break;
        }
    }
    touchColumn(x, z);
}

ChunkManager::LightJob ChunkManager::makeLightJob(int x, int z)
{
    LightJob job;
    job.x = x;
    job.z = z;
    job.worldGeneration = worldGeneration;
    job.epoch = touchCounter;
    const VoxelWorld& view = world;
    for (int dz = -1; dz <= 1; ++dz) {
        for (int dx = -1; dx <= 1; ++dx) {
            const int columnX = x + dx;
            const int columnZ = z + dz;
            if ((dx != 0 || dz != 0) && lightPendingColumns.contains(columnKey(columnX, columnZ)))
                continue;
            for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy)
                if (const VoxelChunk* chunk = view.findChunk({ columnX, cy, columnZ }))
                    job.chunks.emplace_back(Int3{ columnX, cy, columnZ }, *chunk);
        }
    }
    return job;
}

void ChunkManager::startLightJobs(std::size_t maxStarts)
{
    if (!asyncLighting || lightQueue.empty())
        return;
    const std::size_t maxRunning = std::max<std::size_t>(1, workers.size());
    std::vector<LightJob> started;
    std::size_t i = 0;
    while (i < lightQueue.size() && i < kLightScanLimit && started.size() < maxStarts && runningLightJobs < maxRunning) {
        const LightEntry entry = lightQueue[i];
        if (entry.running) {
            ++i;
            continue;
        }
        if (!hasTerrain(entry.x, entry.z)) {
            removeLightEntry(i);
            continue;
        }
        bool conflicts = false;
        for (std::size_t earlier = 0; earlier < i && !conflicts; ++earlier)
            conflicts = std::abs(lightQueue[earlier].x - entry.x) <= kLightConflictSpan &&
                        std::abs(lightQueue[earlier].z - entry.z) <= kLightConflictSpan;
        if (!conflicts) {
            lightQueue[i].running = true;
            ++runningLightJobs;
            started.push_back(makeLightJob(entry.x, entry.z));
        }
        ++i;
    }
    if (started.empty())
        return;
    {
        std::lock_guard jobsLock(jobsMutex);
        for (LightJob& job : started)
            lightJobs.push_back(std::move(job));
    }
    jobsCv.notify_all();
}

ChunkManager::LightOutput ChunkManager::computeLight(LightJob& job)
{
    LightOutput output;
    try {
        VoxelWorld local;
        std::unordered_set<Int3, Int3Hash> original;
        for (auto& [coord, chunk] : job.chunks) {
            original.insert(coord);
            local.insertChunk(coord, chunk);
        }
        const std::vector<Int3> changed = Lighting::lightColumn(local, job.x, job.z);
        const VoxelWorld& view = local;
        output.changes.reserve(changed.size());
        for (const Int3& coord : changed) {
            const VoxelChunk* chunk = view.findChunk(coord);
            if (!chunk)
                continue;
            LightChange& change = output.changes.emplace_back();
            change.coordinate = coord;
            change.created = !original.contains(coord);
            change.light = chunk->lightData();
        }
    } catch (...) {
        output.failed = true;
        output.changes.clear();
    }
    return output;
}

void ChunkManager::applyLight(const LightOutput& output)
{
    for (const LightChange& change : output.changes) {
        VoxelChunk* chunk = world.findChunk(change.coordinate);
        if (!chunk) {
            if (!change.created)
                continue;
            chunk = &world.ensureChunk(change.coordinate);
        }
        chunk->lightStorage() = change.light;
        world.markLightChanged(change.coordinate);
    }
}

void ChunkManager::finishLightJob(LightJob& job, LightOutput& output)
{
    std::unique_lock lock(worldMutex);
    if (job.worldGeneration != worldGeneration)
        return;
    std::size_t index = 0;
    while (index < lightQueue.size() && !(lightQueue[index].running && lightQueue[index].x == job.x && lightQueue[index].z == job.z))
        ++index;
    if (index == lightQueue.size())
        return;

    --runningLightJobs;
    ++finishedLightJobs;
    lightQueue[index].running = false;
    if (!hasTerrain(job.x, job.z)) {
        removeLightEntry(index);
    } else if (output.failed || lightJobIsStale(job)) {
        if (++lightQueue[index].attempts >= kMaxLightAttempts) {
            LightJob again = makeLightJob(job.x, job.z);
            LightOutput direct = computeLight(again);
            if (direct.failed) {
                logWarning("Lighting job for column ({}, {}) failed; lighting it in place", job.x, job.z);
                Lighting::lightColumn(world, job.x, job.z, [this, &job](int x, int z) {
                    return (x != job.x || z != job.z) && lightPendingColumns.contains(columnKey(x, z));
                });
            } else {
                applyLight(direct);
            }
            removeLightEntry(index);
        }
    } else {
        applyLight(output);
        removeLightEntry(index);
    }
    startLightJobs(kLightStartsPerStep);
    relightDeferredEdits();
    lock.unlock();
    lightCv.notify_all();
}

void ChunkManager::relightDeferredEdits()
{
    if (deferredEdits.empty())
        return;
    std::vector<Int3> waiting;
    std::vector<Int3> ready;
    for (const Int3& edit : deferredEdits)
        (lightBlocks(floorDiv(edit.x, ChunkSize), floorDiv(edit.z, ChunkSize)) ? waiting : ready).push_back(edit);
    deferredEdits = std::move(waiting);
    if (!ready.empty())
        relightEdits(ready);
}

void ChunkManager::generate(const GenerationJob& job)
{
    GeneratedColumn column{ .x = job.x, .z = job.z, .worldGeneration = job.worldGeneration };
    const auto generated = [&job] {
        VoxelWorld scratch;
        generateColumn(scratch, job.config, job.x, job.z);
        return scratch;
    };
    try {
        if (storage) {
            if (const std::optional<std::string> saved = storage->readColumn(job.x, job.z)) {
                std::optional<SavedColumn> decoded = decodeColumn(*saved, job.x, job.z);
                if (decoded && !decoded->chunks.empty()) {
                    column.chunks = std::move(decoded->chunks);
                    column.active = std::move(decoded->active);
                    column.fromStorage = true;
                    if (const std::vector<int> missing = missingLayers(column.chunks); !missing.empty()) {
                        const VoxelWorld original = generated();
                        for (const int cy : missing) {
                            const Int3 coord{ job.x, cy, job.z };
                            const VoxelChunk* chunk = original.findChunk(coord);
                            column.chunks.emplace_back(coord, chunk ? *chunk : VoxelChunk{});
                        }
                        column.repaired = true;
                        logWarning("Chunk column ({}, {}) was saved with {} missing chunks; restored the original terrain there", job.x,
                                   job.z, missing.size());
                    }
                } else {
                    storage->noteDamaged(job.x, job.z);
                }
            }
        }
        if (!column.fromStorage) {
            const VoxelWorld fresh = generated();
            for (const Int3& coord : fresh.chunkCoordinates())
                column.chunks.emplace_back(coord, *fresh.findChunk(coord));
        }
        column.buildSucceeded = !column.chunks.empty();
    } catch (const std::exception& error) {
        column.buildSucceeded = false;
        logWarning("Terrain generation failed for column ({}, {}): {}", job.x, job.z, error.what());
    } catch (...) {
        column.buildSucceeded = false;
        logWarning("Terrain generation failed for column ({}, {}): unknown exception", job.x, job.z);
    }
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
        std::optional<LightJob> light;
        MeshJob job{};
        {
            std::unique_lock lock(jobsMutex);
            jobsCv.wait(lock, [this] { return stopping || !lightJobs.empty() || !generationJobs.empty() || !jobs.empty(); });
            if (stopping)
                return;
            const bool bothQueuesReady = !generationJobs.empty() && !jobs.empty();
            if (!lightJobs.empty()) {
                light = std::move(lightJobs.front());
                lightJobs.pop_front();
            } else if (!generationJobs.empty() && (jobs.empty() || preferGenerationJobs)) {
                generation = std::move(generationJobs.front());
                generationJobs.pop_front();
                ++activeGenerations;
                if (bothQueuesReady)
                    preferGenerationJobs = false;
            } else {
                job = std::move(jobs.front());
                jobs.pop_front();
                ++activeWorkers;
                if (bothQueuesReady)
                    preferGenerationJobs = true;
            }
        }
        if (light) {
            LightOutput output = computeLight(*light);
            finishLightJob(*light, output);
            continue;
        }
        if (generation) {
            generate(*generation);
            continue;
        }

        ChunkMeshBuildResult result{ job.snapshot.coordinate, job.snapshot.revisionToken, job.worldGeneration, {}, true };
        try {
            result.mesh = GreedyMesher::build(job.snapshot);
        } catch (...) {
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
}

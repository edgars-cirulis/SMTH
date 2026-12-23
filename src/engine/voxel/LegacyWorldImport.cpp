#include "LegacyWorldImport.hpp"

#include "Blocks.hpp"
#include "StarterWorld.hpp"
#include "VoxelWorld.hpp"
#include "WorldGenerator.hpp"

#include <algorithm>
#include <atomic>
#include <exception>
#include <mutex>
#include <thread>
#include <utility>
#include <vector>

namespace Engine::Voxel {
namespace {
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

void applyColumnEdits(VoxelWorld& world, const WorldEdits::Column& column)
{
    for (const auto& [position, id] : column) {
        if (id != Air)
            fillColumnUpTo(world, position.x, position.y, position.z);
        world.setBlock(position.x, position.y, position.z, id);
        for (int above = position.y + 1;
             !canSupportPlant(id) && above <= WorldMaxY && isPlant(world.getBlock(position.x, above, position.z)); ++above)
            world.setBlock(position.x, above, position.z, Air);
    }
}

ColumnChunks columnChunks(const VoxelWorld& world, int x, int z)
{
    ColumnChunks chunks{};
    for (int i = 0; i < kColumnChunkCount; ++i)
        chunks[static_cast<std::size_t>(i)] = world.findChunk({ x, WorldMinChunkY + i, z });
    return chunks;
}
}

std::size_t importLegacyWorld(const WorldEdits& edits, std::uint32_t seed, WorldStorage& storage)
{
    const StarterPlan plan = planStarterWorld({ .seed = seed });
    VoxelWorld starter;
    buildStarterWorld(starter, plan);

    std::vector<std::pair<Int3, const WorldEdits::Column*>> work;
    work.reserve(edits.columns().size());
    for (const auto& [key, column] : edits.columns())
        work.emplace_back(key, &column);

    const auto importColumn = [&](const Int3& key, const WorldEdits::Column& column) {
        VoxelWorld scratch;
        if (starter.findChunk({ key.x, TerrainMinChunkY, key.z })) {
            for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy)
                if (const VoxelChunk* chunk = starter.findChunk({ key.x, cy, key.z }))
                    scratch.insertChunk({ key.x, cy, key.z }, VoxelChunk(*chunk));
        } else {
            generateColumn(scratch, plan.config, key.x, key.z);
        }
        applyColumnEdits(scratch, column);
        std::vector<Int3> active;
        for (const auto& [position, id] : column) {
            const BlockId now = scratch.getBlock(position.x, position.y, position.z);
            if (isWater(now) || blockDefinition(now).affectedByGravity)
                active.push_back(position);
        }
        storage.writeColumn(key.x, key.z, encodeColumn(key.x, key.z, columnChunks(scratch, key.x, key.z), active));
    };

    std::atomic<std::size_t> next{ 0 };
    std::exception_ptr failure;
    std::mutex failureMutex;
    const auto run = [&] {
        for (std::size_t index = next.fetch_add(1); index < work.size(); index = next.fetch_add(1)) {
            try {
                importColumn(work[index].first, *work[index].second);
            } catch (...) {
                std::lock_guard lock(failureMutex);
                if (!failure)
                    failure = std::current_exception();
                next.store(work.size());
            }
        }
    };
    const std::size_t threads = std::clamp<std::size_t>(std::thread::hardware_concurrency(), 1, std::max<std::size_t>(work.size(), 1));
    std::vector<std::thread> pool;
    for (std::size_t i = 1; i < threads; ++i)
        pool.emplace_back(run);
    run();
    for (std::thread& thread : pool)
        thread.join();
    if (failure)
        std::rethrow_exception(failure);

    storage.flush();
    return work.size();
}
}

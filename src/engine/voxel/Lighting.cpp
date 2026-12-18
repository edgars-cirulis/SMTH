#include "Lighting.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <array>
#include <cstdint>

namespace Engine::Voxel {
namespace {

// Light never reaches further than this many blocks from where it starts.
constexpr int kReach = MaxLight - 1;

struct Rect {
    int x0 = 0;
    int z0 = 0;
    int x1 = 0;
    int z1 = 0;  // Inclusive block coordinates.

    bool contains(int x, int z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};

// Dense working copy of the blocks around the area that is being lit. It has a
// one-block frame of solid blocks so that the flood fill needs no bounds checks.
// Reused between calls; lighting runs on one thread at a time.
struct Scratch {
    std::vector<std::uint8_t> opacity;
    std::vector<std::uint8_t> sky;
    std::vector<std::uint8_t> block;
    std::vector<std::uint32_t> queue;
};

Scratch& scratch()
{
    static thread_local Scratch instance;
    return instance;
}

std::vector<Int3> relight(VoxelWorld& world, const Rect& region, int margin)
{
    // The volume is the region plus the border it can send light into, or that
    // can send light into it.
    const Rect volume{ region.x0 - margin, region.z0 - margin, region.x1 + margin, region.z1 + margin };
    const int cx0 = floorDiv(volume.x0, ChunkSize);
    const int cx1 = floorDiv(volume.x1, ChunkSize);
    const int cz0 = floorDiv(volume.z0, ChunkSize);
    const int cz1 = floorDiv(volume.z1, ChunkSize);
    const int columnsX = cx1 - cx0 + 1;
    const auto columnIndex = [&](int cx, int cz) { return static_cast<std::size_t>((cz - cz0) * columnsX + (cx - cx0)); };

    // Which columns are loaded, and how tall the loaded part is.
    std::vector<std::uint8_t> loaded(static_cast<std::size_t>(columnsX * (cz1 - cz0 + 1)), 0);
    int lowestLayer = WorldMaxChunkY + 1;
    int highestLayer = WorldMinChunkY - 1;
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy) {
                if (!world.findChunk({ cx, cy, cz }))
                    continue;
                loaded[columnIndex(cx, cz)] = 1;
                lowestLayer = std::min(lowestLayer, cy);
                highestLayer = std::max(highestLayer, cy);
            }
        }
    }
    if (highestLayer < lowestLayer)
        return {};
    // An empty layer on top lets the sky shine into the volume.
    highestLayer = std::min(highestLayer + 1, WorldMaxChunkY);

    const int y0 = lowestLayer * ChunkSize;
    const int y1 = highestLayer * ChunkSize + ChunkSize - 1;
    const int width = volume.x1 - volume.x0 + 3;  // Including the frame.
    const int depth = volume.z1 - volume.z0 + 3;
    const int height = y1 - y0 + 3;
    const int layerStride = width * depth;
    const auto at = [&](int x, int y, int z) {
        return static_cast<std::size_t>((y - y0 + 1) * layerStride + (z - volume.z0 + 1) * width + (x - volume.x0 + 1));
    };

    Scratch& work = scratch();
    const std::size_t cells = static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) * static_cast<std::size_t>(height);
    work.opacity.assign(cells, MaxLight);  // Everything that is not copied below is solid.
    work.sky.assign(cells, 0);
    work.block.assign(cells, 0);
    work.queue.clear();

    // Copy the blocks and the light. Inside the region the old light is dropped:
    // sky light is rebuilt by the column sweep below, block light by the emitters.
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!loaded[columnIndex(cx, cz)])
                continue;
            const int xFrom = std::max(volume.x0, cx * ChunkSize);
            const int xTo = std::min(volume.x1, cx * ChunkSize + ChunkSize - 1);
            const int zFrom = std::max(volume.z0, cz * ChunkSize);
            const int zTo = std::min(volume.z1, cz * ChunkSize + ChunkSize - 1);
            for (int cy = lowestLayer; cy <= highestLayer; ++cy) {
                const VoxelChunk* chunk = world.findChunk({ cx, cy, cz });
                for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize; ++y) {
                    for (int z = zFrom; z <= zTo; ++z) {
                        for (int x = xFrom; x <= xTo; ++x) {
                            const std::size_t i = at(x, y, z);
                            if (!chunk) {
                                // A section that does not exist is open air.
                                work.opacity[i] = 0;
                                work.sky[i] = region.contains(x, z) ? 0 : MaxLight;
                                continue;
                            }
                            const std::size_t local = VoxelChunk::indexOf(x - cx * ChunkSize, y - cy * ChunkSize, z - cz * ChunkSize);
                            const BlockDefinition& definition = blockDefinition(chunk->data()[local]);
                            work.opacity[i] = definition.lightOpacity;
                            if (region.contains(x, z)) {
                                work.block[i] = definition.lightEmission;
                            } else {
                                const std::uint8_t stored = chunk->lightData()[local];
                                work.sky[i] = static_cast<std::uint8_t>(skyLightOf(stored));
                                work.block[i] = static_cast<std::uint8_t>(blockLightOf(stored));
                            }
                        }
                    }
                }
            }
        }
    }

    // Sunlight falls down every column of the region.
    for (int z = std::max(region.z0, volume.z0); z <= std::min(region.z1, volume.z1); ++z) {
        for (int x = std::max(region.x0, volume.x0); x <= std::min(region.x1, volume.x1); ++x) {
            if (!loaded[columnIndex(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize))])
                continue;
            int level = MaxLight;
            for (int y = y1; y >= y0; --y) {
                const std::size_t i = at(x, y, z);
                level = std::max(0, level - work.opacity[i]);
                work.sky[i] = static_cast<std::uint8_t>(level);
            }
        }
    }

    // Start the flood fill from everything that glows: the region itself and the
    // blocks right outside it, whose light may flow in.
    const int seedZ0 = std::max(region.z0 - 1, volume.z0);
    const int seedZ1 = std::min(region.z1 + 1, volume.z1);
    const int seedX0 = std::max(region.x0 - 1, volume.x0);
    const int seedX1 = std::min(region.x1 + 1, volume.x1);
    for (int y = y0; y <= y1; ++y) {
        for (int z = seedZ0; z <= seedZ1; ++z) {
            for (int x = seedX0; x <= seedX1; ++x) {
                const std::size_t i = at(x, y, z);
                if (work.sky[i] > 1 || work.block[i] > 1)
                    work.queue.push_back(static_cast<std::uint32_t>(i));
            }
        }
    }

    // Light only ever moves to a neighbour that has less, so the order does not
    // matter for the result. The last direction is down.
    const std::array<int, 6> steps{ 1, -1, width, -width, layerStride, -layerStride };
    for (std::size_t head = 0; head < work.queue.size(); ++head) {
        const std::size_t i = work.queue[head];
        const int sky = work.sky[i];
        const int block = work.block[i];
        for (std::size_t direction = 0; direction < steps.size(); ++direction) {
            const std::size_t j = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(i) + steps[direction]);
            const int opacity = work.opacity[j];
            if (opacity >= MaxLight)
                continue;
            const int cost = std::max(opacity, 1);
            // Full sunlight passes straight down through air without fading.
            const int nextSky = (direction == 5 && sky == MaxLight && opacity == 0) ? MaxLight : sky - cost;
            const int nextBlock = block - cost;
            bool raised = false;
            if (nextSky > work.sky[j]) {
                work.sky[j] = static_cast<std::uint8_t>(nextSky);
                raised = true;
            }
            if (nextBlock > work.block[j]) {
                work.block[j] = static_cast<std::uint8_t>(nextBlock);
                raised = true;
            }
            if (raised)
                work.queue.push_back(static_cast<std::uint32_t>(j));
        }
    }

    // Write back, remembering which sections changed.
    std::vector<Int3> changed;
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!loaded[columnIndex(cx, cz)])
                continue;
            const int xFrom = std::max(volume.x0, cx * ChunkSize);
            const int xTo = std::min(volume.x1, cx * ChunkSize + ChunkSize - 1);
            const int zFrom = std::max(volume.z0, cz * ChunkSize);
            const int zTo = std::min(volume.z1, cz * ChunkSize + ChunkSize - 1);
            for (int cy = lowestLayer; cy <= highestLayer; ++cy) {
                const Int3 coord{ cx, cy, cz };
                VoxelChunk* chunk = world.findChunk(coord);
                const auto lit = [&](int x, int y, int z) {
                    const std::size_t i = at(x, y, z);
                    return packLight(work.sky[i], work.block[i]);
                };

                bool differs = false;
                for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize && !differs; ++y) {
                    for (int z = zFrom; z <= zTo && !differs; ++z) {
                        for (int x = xFrom; x <= xTo; ++x) {
                            const std::uint8_t previous =
                                chunk ? chunk->lightData()[VoxelChunk::indexOf(x - cx * ChunkSize, y - cy * ChunkSize, z - cz * ChunkSize)]
                                      : kFullSkyLight;
                            if (lit(x, y, z) != previous) {
                                differs = true;
                                break;
                            }
                        }
                    }
                }
                if (!differs)
                    continue;

                // Light that reaches a section above the terrain, which is not
                // stored until something needs it, creates that section.
                if (!chunk)
                    chunk = &world.ensureChunk(coord);
                auto& storage = chunk->lightStorage();
                for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize; ++y)
                    for (int z = zFrom; z <= zTo; ++z)
                        for (int x = xFrom; x <= xTo; ++x)
                            storage[VoxelChunk::indexOf(x - cx * ChunkSize, y - cy * ChunkSize, z - cz * ChunkSize)] = lit(x, y, z);
                changed.push_back(coord);
            }
        }
    }
    for (const Int3& coord : changed)
        world.markLightChanged(coord);
    return changed;
}

}  // namespace

std::vector<Int3> Lighting::lightAll(VoxelWorld& world)
{
    if (world.chunkCount() == 0)
        return {};
    Rect all{ 0, 0, 0, 0 };
    bool first = true;
    for (const auto& [coord, chunk] : world.allChunks()) {
        const Rect column{ coord.x * ChunkSize, coord.z * ChunkSize, coord.x * ChunkSize + ChunkSize - 1,
                           coord.z * ChunkSize + ChunkSize - 1 };
        if (first) {
            all = column;
            first = false;
            continue;
        }
        all = { std::min(all.x0, column.x0), std::min(all.z0, column.z0), std::max(all.x1, column.x1), std::max(all.z1, column.z1) };
    }
    return relight(world, all, 0);
}

std::vector<Int3> Lighting::lightColumn(VoxelWorld& world, int columnX, int columnZ)
{
    const Rect column{ columnX * ChunkSize, columnZ * ChunkSize, columnX * ChunkSize + ChunkSize - 1, columnZ * ChunkSize + ChunkSize - 1 };
    return relight(world, column, kReach);
}

std::vector<Int3> Lighting::updateAfterEdit(VoxelWorld& world, int x, int y, int z)
{
    (void)y;  // The column sweep covers the whole height.
    // Everything within reach of the block can change; the blocks just outside
    // keep their light and feed the fill from the edge.
    return relight(world, { x - kReach, z - kReach, x + kReach, z + kReach }, 1);
}

}  // namespace Engine::Voxel

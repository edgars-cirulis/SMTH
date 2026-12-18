#include "Lighting.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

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

// How much light each block stops and gives off, by id. The last entry stands for the ids that are
// not blocks, which behave like air.
struct LightTables {
    std::array<std::uint8_t, Blocks::LastBlock + 2> opacity{};
    std::array<std::uint8_t, Blocks::LastBlock + 2> emission{};

    LightTables()
    {
        for (std::size_t id = 0; id < opacity.size(); ++id) {
            const BlockDefinition& definition = blockDefinition(id <= Blocks::LastBlock ? static_cast<BlockId>(id) : Air);
            opacity[id] = definition.lightOpacity;
            emission[id] = definition.lightEmission;
        }
    }
    static std::size_t slot(BlockId id) noexcept { return id <= Blocks::LastBlock ? id : Blocks::LastBlock + 1; }
};

const LightTables& lightTables()
{
    static const LightTables tables;
    return tables;
}

bool allZero(const std::uint8_t* data, std::size_t count) noexcept
{
    std::uint64_t any = 0;
    std::size_t i = 0;
    for (; i + sizeof(std::uint64_t) <= count; i += sizeof(std::uint64_t)) {
        std::uint64_t word;
        std::memcpy(&word, data + i, sizeof(word));
        any |= word;
    }
    for (; i < count; ++i)
        any |= data[i];
    return any == 0;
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

    // Which sections are loaded, and how tall the loaded part is.
    constexpr int kLayers = WorldMaxChunkY - WorldMinChunkY + 1;
    const std::size_t columnCount = static_cast<std::size_t>(columnsX * (cz1 - cz0 + 1));
    std::vector<VoxelChunk*> sections(columnCount * kLayers, nullptr);
    const auto section = [&](int cx, int cy, int cz) -> VoxelChunk*& {
        return sections[columnIndex(cx, cz) * kLayers + static_cast<std::size_t>(cy - WorldMinChunkY)];
    };
    std::vector<std::uint8_t> loaded(columnCount, 0);
    int lowestLayer = WorldMaxChunkY + 1;
    int highestLayer = WorldMinChunkY - 1;
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy) {
                VoxelChunk* chunk = world.findChunk({ cx, cy, cz });
                if (!chunk)
                    continue;
                section(cx, cy, cz) = chunk;
                loaded[columnIndex(cx, cz)] = 1;
                lowestLayer = std::min(lowestLayer, cy);
                highestLayer = std::max(highestLayer, cy);
            }
        }
    }
    if (highestLayer < lowestLayer)
        return {};
    // Rock, with every block stopping all light, is dark whatever is around it. Its cells keep the solid,
    // unlit values the volume starts with, so they are not copied. One that is dark already is not written
    // back either; one inside the region is, as zero, because its old light is dropped.
    enum : std::uint8_t { kLit = 0, kDarkRock = 1, kDarkRockInRegion = 2 };
    std::vector<std::uint8_t> darkRock(sections.size(), kLit);
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            const bool insideRegion = cx * ChunkSize >= region.x0 && cx * ChunkSize + ChunkSize - 1 <= region.x1 &&
                                      cz * ChunkSize >= region.z0 && cz * ChunkSize + ChunkSize - 1 <= region.z1;
            for (int cy = WorldMinChunkY; cy <= WorldMaxChunkY; ++cy) {
                const VoxelChunk* chunk = section(cx, cy, cz);
                if (!chunk || !chunk->isLightProof())
                    continue;
                std::uint8_t& state = darkRock[columnIndex(cx, cz) * kLayers + static_cast<std::size_t>(cy - WorldMinChunkY)];
                if (allZero(chunk->lightData().data(), ChunkBlockCount))
                    state = kDarkRock;
                else if (insideRegion)
                    state = kDarkRockInRegion;
            }
        }
    }
    const auto darkRockState = [&](int cx, int cy, int cz) {
        return darkRock[columnIndex(cx, cz) * kLayers + static_cast<std::size_t>(cy - WorldMinChunkY)];
    };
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
    std::uint8_t* const opacityCells = work.opacity.data();
    std::uint8_t* const skyCells = work.sky.data();
    std::uint8_t* const blockCells = work.block.data();

    // Copy the blocks and the light, a row of the section at a time. Inside the region the old light is
    // dropped: sky light is rebuilt by the column sweep below, block light by the emitters.
    const LightTables& tables = lightTables();
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            if (!loaded[columnIndex(cx, cz)])
                continue;
            const int xFrom = std::max(volume.x0, cx * ChunkSize);
            const int xTo = std::min(volume.x1, cx * ChunkSize + ChunkSize - 1);
            const int zFrom = std::max(volume.z0, cz * ChunkSize);
            const int zTo = std::min(volume.z1, cz * ChunkSize + ChunkSize - 1);
            const int count = xTo - xFrom + 1;
            for (int cy = lowestLayer; cy <= highestLayer; ++cy) {
                if (darkRockState(cx, cy, cz) != kLit)
                    continue;
                const VoxelChunk* chunk = section(cx, cy, cz);
                for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize; ++y) {
                    for (int z = zFrom; z <= zTo; ++z) {
                        const std::size_t first = at(xFrom, y, z);
                        // The cells of this row that are in the region: [inFrom, inTo].
                        const bool rowInRegion = z >= region.z0 && z <= region.z1;
                        const int inFrom = rowInRegion ? std::max(xFrom, region.x0) : xTo + 1;
                        const int inTo = rowInRegion ? std::min(xTo, region.x1) : xTo;
                        if (!chunk) {
                            // A section that does not exist is open air.
                            std::fill_n(opacityCells + first, count, std::uint8_t{ 0 });
                            std::fill_n(skyCells + first, count, static_cast<std::uint8_t>(MaxLight));
                            if (inFrom <= inTo)
                                std::fill_n(skyCells + first + (inFrom - xFrom), inTo - inFrom + 1, std::uint8_t{ 0 });
                            continue;
                        }
                        const std::size_t local = VoxelChunk::indexOf(xFrom - cx * ChunkSize, y - cy * ChunkSize, z - cz * ChunkSize);
                        const BlockId* blocks = chunk->data().data() + local;
                        const std::uint8_t* light = chunk->lightData().data() + local;
                        for (int k = 0; k < count; ++k) {
                            const std::size_t block = LightTables::slot(blocks[k]);
                            opacityCells[first + k] = tables.opacity[block];
                            const std::uint8_t stored = light[k];
                            skyCells[first + k] = stored & 0x0F;
                            blockCells[first + k] = static_cast<std::uint8_t>(stored >> 4);
                        }
                        for (int x = inFrom; x <= inTo; ++x) {
                            const std::size_t i = first + static_cast<std::size_t>(x - xFrom);
                            skyCells[i] = 0;
                            blockCells[i] = tables.emission[LightTables::slot(blocks[x - xFrom])];
                        }
                    }
                }
            }
        }
    }

    // Sunlight falls down every column of the region, one layer at a time so that memory is read in order.
    {
        const int rx0 = std::max(region.x0, volume.x0);
        const int rx1 = std::min(region.x1, volume.x1);
        const int rz0 = std::max(region.z0, volume.z0);
        const int rz1 = std::min(region.z1, volume.z1);
        const int rw = rx1 - rx0 + 1;
        const int rd = rz1 - rz0 + 1;
        if (rw > 0 && rd > 0) {
            std::vector<std::uint8_t> level(static_cast<std::size_t>(rw * rd), static_cast<std::uint8_t>(MaxLight));
            std::vector<std::uint8_t> active(static_cast<std::size_t>(rw * rd), 0);
            for (int z = rz0; z <= rz1; ++z)
                for (int x = rx0; x <= rx1; ++x)
                    active[static_cast<std::size_t>((z - rz0) * rw + (x - rx0))] =
                        loaded[columnIndex(floorDiv(x, ChunkSize), floorDiv(z, ChunkSize))];
            for (int y = y1; y >= y0; --y) {
                for (int z = rz0; z <= rz1; ++z) {
                    const std::size_t first = at(rx0, y, z);
                    const std::size_t row = static_cast<std::size_t>((z - rz0) * rw);
                    for (int k = 0; k < rw; ++k) {
                        if (!active[row + static_cast<std::size_t>(k)])
                            continue;
                        const int next = std::max(0, static_cast<int>(level[row + static_cast<std::size_t>(k)]) - opacityCells[first + k]);
                        level[row + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(next);
                        skyCells[first + k] = static_cast<std::uint8_t>(next);
                    }
                }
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
            const std::size_t first = at(seedX0, y, z);
            for (int k = 0; k <= seedX1 - seedX0; ++k) {
                if (skyCells[first + k] > 1 || blockCells[first + k] > 1)
                    work.queue.push_back(static_cast<std::uint32_t>(first + k));
            }
        }
    }

    // Light only ever moves to a neighbour that has less, so the order does not
    // matter for the result. The last direction is down.
    const std::array<int, 6> steps{ 1, -1, width, -width, layerStride, -layerStride };
    for (std::size_t head = 0; head < work.queue.size(); ++head) {
        const std::size_t i = work.queue[head];
        const int sky = skyCells[i];
        const int block = blockCells[i];
        for (std::size_t direction = 0; direction < steps.size(); ++direction) {
            const std::size_t j = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(i) + steps[direction]);
            const int opacity = opacityCells[j];
            if (opacity >= MaxLight)
                continue;
            const int cost = std::max(opacity, 1);
            // Full sunlight passes straight down through air without fading.
            const int nextSky = (direction == 5 && sky == MaxLight && opacity == 0) ? MaxLight : sky - cost;
            const int nextBlock = block - cost;
            bool raised = false;
            if (nextSky > skyCells[j]) {
                skyCells[j] = static_cast<std::uint8_t>(nextSky);
                raised = true;
            }
            if (nextBlock > blockCells[j]) {
                blockCells[j] = static_cast<std::uint8_t>(nextBlock);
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
            const int count = xTo - xFrom + 1;
            for (int cy = lowestLayer; cy <= highestLayer; ++cy) {
                const std::uint8_t rock = darkRockState(cx, cy, cz);
                if (rock == kDarkRock)
                    continue;
                const Int3 coord{ cx, cy, cz };
                VoxelChunk* chunk = section(cx, cy, cz);
                if (rock == kDarkRockInRegion) {
                    // The whole section is in the region, so all of it is rewritten.
                    std::memset(chunk->lightStorage().data(), 0, ChunkBlockCount);
                    changed.push_back(coord);
                    continue;
                }
                const auto lit = [&](std::size_t i) { return packLight(skyCells[i], blockCells[i]); };

                bool differs = false;
                if (!chunk) {
                    // Light that reaches a section above the terrain, which is not stored until
                    // something needs it, creates that section.
                    for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize && !differs; ++y) {
                        for (int z = zFrom; z <= zTo && !differs; ++z) {
                            const std::size_t first = at(xFrom, y, z);
                            for (int k = 0; k < count; ++k) {
                                if (lit(first + k) != kFullSkyLight) {
                                    differs = true;
                                    break;
                                }
                            }
                        }
                    }
                    if (!differs)
                        continue;
                    chunk = &world.ensureChunk(coord);
                }

                std::uint8_t* storage = chunk->lightStorage().data();
                for (int y = cy * ChunkSize; y < cy * ChunkSize + ChunkSize; ++y) {
                    for (int z = zFrom; z <= zTo; ++z) {
                        const std::size_t first = at(xFrom, y, z);
                        std::uint8_t* row = storage + VoxelChunk::indexOf(xFrom - cx * ChunkSize, y - cy * ChunkSize, z - cz * ChunkSize);
                        for (int k = 0; k < count; ++k) {
                            const std::uint8_t value = lit(first + k);
                            differs |= row[k] != value;
                            row[k] = value;
                        }
                    }
                }
                if (differs)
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

std::vector<Int3> Lighting::updateAfterEdits(VoxelWorld& world, int minX, int minZ, int maxX, int maxZ)
{
    return relight(world, { minX - kReach, minZ - kReach, maxX + kReach, maxZ + kReach }, 1);
}

}  // namespace Engine::Voxel

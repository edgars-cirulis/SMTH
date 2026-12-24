#include "Lighting.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>

namespace Engine::Voxel {
namespace {
constexpr int kReach = MaxLight - 1;

struct Rect {
    int x0 = 0;
    int z0 = 0;
    int x1 = 0;
    int z1 = 0;

    bool contains(int x, int z) const { return x >= x0 && x <= x1 && z >= z0 && z <= z1; }
};

struct Layers {
    int lowest = WorldMinY;
    int highest = WorldMaxY;
};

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

struct LightTables {
    std::array<std::uint8_t, detail::kBlockCount + 1> opacity{};
    std::array<std::uint8_t, detail::kBlockCount + 1> emission{};

    LightTables()
    {
        for (std::size_t id = 0; id < opacity.size(); ++id) {
            const BlockDefinition& definition = blockDefinition(id < detail::kBlockCount ? static_cast<BlockId>(id) : Air);
            opacity[id] = definition.lightOpacity;
            emission[id] = definition.lightEmission;
        }
    }
    static std::size_t slot(BlockId id) noexcept { return id < detail::kBlockCount ? id : detail::kBlockCount; }
};

const LightTables& lightTables()
{
    static const LightTables tables;
    return tables;
}

int lowestLitThrough(const VoxelWorld& world, Int3 edit)
{
    const LightTables& tables = lightTables();
    int level = MaxLight;
    int y = edit.y;
    while (y > WorldMinY && level > 0) {
        --y;
        level -= tables.opacity[LightTables::slot(world.getBlock(edit.x, y, edit.z))];
    }
    return y;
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

void lowerThroughChunk(std::uint8_t* level, const Rect& region, const VoxelChunk& chunk, Int3 coord, int bottom)
{
    const LightTables& tables = lightTables();
    const int width = region.x1 - region.x0 + 1;
    const int xFrom = std::max(region.x0, coord.x * ChunkSize);
    const int xTo = std::min(region.x1, coord.x * ChunkSize + ChunkSize - 1);
    const int zFrom = std::max(region.z0, coord.z * ChunkSize);
    const int zTo = std::min(region.z1, coord.z * ChunkSize + ChunkSize - 1);
    for (int y = coord.y * ChunkSize + ChunkSize - 1; y >= std::max(bottom, coord.y * ChunkSize); --y) {
        for (int z = zFrom; z <= zTo; ++z) {
            const BlockId* blocks =
                chunk.data().data() + VoxelChunk::indexOf(xFrom - coord.x * ChunkSize, y - coord.y * ChunkSize, z - coord.z * ChunkSize);
            std::uint8_t* row = level + (z - region.z0) * width + (xFrom - region.x0);
            for (int k = 0; k <= xTo - xFrom; ++k)
                row[k] = static_cast<std::uint8_t>(std::max(0, row[k] - tables.opacity[LightTables::slot(blocks[k])]));
        }
    }
}

std::vector<Int3> relight(VoxelWorld& world,
                          const Rect& region,
                          int margin,
                          const Lighting::ColumnFilter& ignored,
                          const Layers& layers = {})
{
    const Rect volume{ region.x0 - margin, region.z0 - margin, region.x1 + margin, region.z1 + margin };
    const int cx0 = floorDiv(volume.x0, ChunkSize);
    const int cx1 = floorDiv(volume.x1, ChunkSize);
    const int cz0 = floorDiv(volume.z0, ChunkSize);
    const int cz1 = floorDiv(volume.z1, ChunkSize);
    const int columnsX = cx1 - cx0 + 1;
    const auto columnIndex = [&](int cx, int cz) { return static_cast<std::size_t>((cz - cz0) * columnsX + (cx - cx0)); };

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
            if (ignored && ignored(cx, cz))
                continue;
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
    const int fullBottom = lowestLayer * ChunkSize;
    const int fullTop = std::min(highestLayer + 1, WorldMaxChunkY) * ChunkSize + ChunkSize - 1;
    const int lowestLit = std::max(layers.lowest, fullBottom);
    const int highestLit = std::min(layers.highest, fullTop);
    if (highestLit < lowestLit)
        return {};
    const int y0 = std::max(lowestLit - 1, fullBottom);
    const int y1 = std::min(highestLit + 1, fullTop);
    lowestLayer = floorDiv(y0, ChunkSize);
    highestLayer = floorDiv(y1, ChunkSize);

    enum : std::uint8_t { kLit = 0, kDarkRock = 1, kDarkRockInRegion = 2 };
    std::vector<std::uint8_t> darkRock(sections.size(), kLit);
    for (int cz = cz0; cz <= cz1; ++cz) {
        for (int cx = cx0; cx <= cx1; ++cx) {
            const bool insideRegion = cx * ChunkSize >= region.x0 && cx * ChunkSize + ChunkSize - 1 <= region.x1 &&
                                      cz * ChunkSize >= region.z0 && cz * ChunkSize + ChunkSize - 1 <= region.z1;
            for (int cy = lowestLayer; cy <= highestLayer; ++cy) {
                const VoxelChunk* chunk = section(cx, cy, cz);
                if (!chunk || !chunk->isLightProof())
                    continue;
                std::uint8_t& state = darkRock[columnIndex(cx, cz) * kLayers + static_cast<std::size_t>(cy - WorldMinChunkY)];
                const bool insideLayers = cy * ChunkSize >= lowestLit && cy * ChunkSize + ChunkSize - 1 <= highestLit;
                if (allZero(chunk->lightData().data(), ChunkBlockCount))
                    state = kDarkRock;
                else if (insideRegion && insideLayers)
                    state = kDarkRockInRegion;
            }
        }
    }
    const auto darkRockState = [&](int cx, int cy, int cz) {
        return darkRock[columnIndex(cx, cz) * kLayers + static_cast<std::size_t>(cy - WorldMinChunkY)];
    };

    const int width = volume.x1 - volume.x0 + 3;
    const int depth = volume.z1 - volume.z0 + 3;
    const int height = y1 - y0 + 3;
    const int layerStride = width * depth;
    const auto at = [&](int x, int y, int z) {
        return static_cast<std::size_t>((y - y0 + 1) * layerStride + (z - volume.z0 + 1) * width + (x - volume.x0 + 1));
    };

    Scratch& work = scratch();
    const std::size_t cells = static_cast<std::size_t>(width) * static_cast<std::size_t>(depth) * static_cast<std::size_t>(height);
    work.opacity.assign(cells, MaxLight);
    work.sky.assign(cells, 0);
    work.block.assign(cells, 0);
    work.queue.clear();
    std::uint8_t* const opacityCells = work.opacity.data();
    std::uint8_t* const skyCells = work.sky.data();
    std::uint8_t* const blockCells = work.block.data();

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
                const int yFrom = std::max(y0, cy * ChunkSize);
                const int yTo = std::min(y1, cy * ChunkSize + ChunkSize - 1);
                for (int y = yFrom; y <= yTo; ++y) {
                    for (int z = zFrom; z <= zTo; ++z) {
                        const std::size_t first = at(xFrom, y, z);
                        const bool rowInRegion = z >= region.z0 && z <= region.z1 && y >= lowestLit && y <= highestLit;
                        const int inFrom = rowInRegion ? std::max(xFrom, region.x0) : xTo + 1;
                        const int inTo = rowInRegion ? std::min(xTo, region.x1) : xTo;
                        if (!chunk) {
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
            const Rect lit{ rx0, rz0, rx1, rz1 };
            for (int cy = floorDiv(fullTop, ChunkSize); highestLit < fullTop && cy >= floorDiv(highestLit + 1, ChunkSize); --cy)
                for (int cz = floorDiv(rz0, ChunkSize); cz <= floorDiv(rz1, ChunkSize); ++cz)
                    for (int cx = floorDiv(rx0, ChunkSize); cx <= floorDiv(rx1, ChunkSize); ++cx)
                        if (const VoxelChunk* chunk = section(cx, cy, cz); chunk && chunk->nonAirCount() > 0)
                            lowerThroughChunk(level.data(), lit, *chunk, { cx, cy, cz }, highestLit + 1);
            for (int y = highestLit; y >= lowestLit; --y) {
                for (int z = rz0; z <= rz1; ++z) {
                    const std::size_t first = at(rx0, y, z);
                    const std::size_t row = static_cast<std::size_t>((z - rz0) * rw);
                    for (int k = 0; k < rw; ++k) {
                        if (!active[row + static_cast<std::size_t>(k)])
                            continue;
                        const int incoming = level[row + static_cast<std::size_t>(k)];
                        const bool partial = opacityCells[first + k] == kPartialLight;
                        const int next = partial ? 0 : std::max(0, incoming - opacityCells[first + k]);
                        level[row + static_cast<std::size_t>(k)] = static_cast<std::uint8_t>(next);
                        skyCells[first + k] = static_cast<std::uint8_t>(partial ? incoming : next);
                    }
                }
            }
        }
    }

    const int seedZ0 = std::max(region.z0 - 1, volume.z0);
    const int seedZ1 = std::min(region.z1 + 1, volume.z1);
    const int seedX0 = std::max(region.x0 - 1, volume.x0);
    const int seedX1 = std::min(region.x1 + 1, volume.x1);
    const int seedDepth = seedZ1 - seedZ0 + 3;
    std::vector<std::uint8_t> settled(static_cast<std::size_t>(seedDepth * (y1 - y0 + 3)), 0);
    const auto rowOf = [&](int y, int z) { return static_cast<std::size_t>((y - y0 + 1) * seedDepth + (z - seedZ0 + 1)); };
    for (int y = y0 - 1; y <= y1 + 1; ++y) {
        for (int z = seedZ0 - 1; z <= seedZ1 + 1; ++z) {
            const std::uint8_t* sky = skyCells + at(seedX0 - 1, y, z);
            const std::uint8_t* opacity = opacityCells + at(seedX0 - 1, y, z);
            unsigned open = 0;
            for (int k = 0; k < seedX1 - seedX0 + 3; ++k)
                open |= static_cast<unsigned>(sky[k] != MaxLight) & static_cast<unsigned>(opacity[k] != kOpaqueLight);
            settled[rowOf(y, z)] = open == 0;
        }
    }
    for (int y = y0; y <= y1; ++y) {
        for (int z = seedZ0; z <= seedZ1; ++z) {
            const std::size_t first = at(seedX0, y, z);
            unsigned lamps = 0;
            for (int k = 0; k <= seedX1 - seedX0; ++k)
                lamps |= static_cast<unsigned>(blockCells[first + k] > 1);
            if (lamps == 0 && settled[rowOf(y, z)] && settled[rowOf(y - 1, z)] && settled[rowOf(y + 1, z)] && settled[rowOf(y, z - 1)] &&
                settled[rowOf(y, z + 1)])
                continue;
            for (int k = 0; k <= seedX1 - seedX0; ++k) {
                if ((skyCells[first + k] > 1 || blockCells[first + k] > 1) && opacityCells[first + k] != kPartialLight)
                    work.queue.push_back(static_cast<std::uint32_t>(first + k));
            }
        }
    }

    const std::array<int, 6> steps{ 1, -1, width, -width, layerStride, -layerStride };
    for (std::size_t head = 0; head < work.queue.size(); ++head) {
        const std::size_t i = work.queue[head];
        const int sky = skyCells[i];
        const int block = blockCells[i];
        for (std::size_t direction = 0; direction < steps.size(); ++direction) {
            const std::size_t j = static_cast<std::size_t>(static_cast<std::ptrdiff_t>(i) + steps[direction]);
            const int opacity = opacityCells[j];
            if (opacity == kOpaqueLight)
                continue;
            const bool receiveOnly = opacity == kPartialLight;
            const int cost = receiveOnly ? 1 : std::max(opacity, 1);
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
            if (raised && !receiveOnly)
                work.queue.push_back(static_cast<std::uint32_t>(j));
        }
    }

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
                    std::memset(chunk->lightStorage().data(), 0, ChunkBlockCount);
                    changed.push_back(coord);
                    continue;
                }
                const auto lit = [&](std::size_t i) { return packLight(skyCells[i], blockCells[i]); };

                bool differs = false;
                const int yFrom = std::max(lowestLit, cy * ChunkSize);
                const int yTo = std::min(highestLit, cy * ChunkSize + ChunkSize - 1);
                if (!chunk) {
                    for (int y = yFrom; y <= yTo && !differs; ++y) {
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
                for (int y = yFrom; y <= yTo; ++y) {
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
}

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
    return relight(world, all, 0, {});
}

std::vector<Int3> Lighting::lightColumn(VoxelWorld& world, int columnX, int columnZ, const ColumnFilter& ignored)
{
    const Rect column{ columnX * ChunkSize, columnZ * ChunkSize, columnX * ChunkSize + ChunkSize - 1, columnZ * ChunkSize + ChunkSize - 1 };
    return relight(world, column, kReach, ignored);
}

std::vector<Int3> Lighting::updateAfterEdit(VoxelWorld& world, Int3 edit, const ColumnFilter& ignored)
{
    return updateAfterEdits(world, { &edit, 1 }, ignored);
}

std::vector<Int3> Lighting::updateAfterEdits(VoxelWorld& world, std::span<const Int3> edits, const ColumnFilter& ignored)
{
    if (edits.empty())
        return {};
    Rect touched{ edits.front().x, edits.front().z, edits.front().x, edits.front().z };
    Layers layers{ edits.front().y, edits.front().y };
    for (const Int3& edit : edits) {
        touched = { std::min(touched.x0, edit.x), std::min(touched.z0, edit.z), std::max(touched.x1, edit.x),
                    std::max(touched.z1, edit.z) };
        layers.lowest = std::min(layers.lowest, lowestLitThrough(world, edit));
        layers.highest = std::max(layers.highest, edit.y);
    }
    return relight(world, { touched.x0 - kReach, touched.z0 - kReach, touched.x1 + kReach, touched.z1 + kReach }, 1, ignored,
                   { layers.lowest - kReach, layers.highest + kReach });
}
}

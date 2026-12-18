// Draws a top-down map of the generated terrain, without starting the game.
//
//   terrain_preview <out.png> [seed] [centerX] [centerZ] [blocksPerPixel] [pixels]
//   terrain_preview --stats [seed]
//
// The map shows the biome, shaded by height; the statistics list how much of the world
// each biome covers and how the climate noise is spread.
#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

using namespace Engine::Voxel;

namespace {

std::uint32_t crc32(const std::uint8_t* data, std::size_t size, std::uint32_t crc = 0)
{
    static const auto table = [] {
        std::array<std::uint32_t, 256> t{};
        for (std::uint32_t i = 0; i < 256; ++i) {
            std::uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1u) ? 0xedb88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    crc = ~crc;
    for (std::size_t i = 0; i < size; ++i)
        crc = table[(crc ^ data[i]) & 0xffu] ^ (crc >> 8);
    return ~crc;
}

void put32(std::vector<std::uint8_t>& out, std::uint32_t value)
{
    for (int shift = 24; shift >= 0; shift -= 8)
        out.push_back(static_cast<std::uint8_t>(value >> shift));
}

void chunk(std::vector<std::uint8_t>& out, const char* type, const std::vector<std::uint8_t>& data)
{
    put32(out, static_cast<std::uint32_t>(data.size()));
    std::vector<std::uint8_t> body(type, type + 4);
    body.insert(body.end(), data.begin(), data.end());
    out.insert(out.end(), body.begin(), body.end());
    put32(out, crc32(body.data(), body.size()));
}

// An uncompressed PNG: small code, large files, readable everywhere.
bool writePng(const std::string& path, int width, int height, const std::vector<std::uint8_t>& rgb)
{
    std::vector<std::uint8_t> raw;
    for (int y = 0; y < height; ++y) {
        raw.push_back(0);
        raw.insert(raw.end(), rgb.begin() + std::size_t(y) * std::size_t(width) * 3,
                   rgb.begin() + std::size_t(y + 1) * std::size_t(width) * 3);
    }
    std::vector<std::uint8_t> z{ 0x78, 0x01 };
    std::uint32_t a = 1, b = 0;
    for (std::uint8_t byte : raw) {
        a = (a + byte) % 65521u;
        b = (b + a) % 65521u;
    }
    for (std::size_t at = 0; at < raw.size(); at += 65535) {
        const std::size_t n = std::min<std::size_t>(65535, raw.size() - at);
        z.push_back(at + n >= raw.size() ? 1 : 0);
        z.push_back(static_cast<std::uint8_t>(n & 0xff));
        z.push_back(static_cast<std::uint8_t>(n >> 8));
        z.push_back(static_cast<std::uint8_t>(~n & 0xff));
        z.push_back(static_cast<std::uint8_t>((~n >> 8) & 0xff));
        z.insert(z.end(), raw.begin() + static_cast<std::ptrdiff_t>(at), raw.begin() + static_cast<std::ptrdiff_t>(at + n));
    }
    put32(z, (b << 16) | a);

    std::vector<std::uint8_t> png{ 0x89, 'P', 'N', 'G', 0x0d, 0x0a, 0x1a, 0x0a };
    std::vector<std::uint8_t> header;
    put32(header, std::uint32_t(width));
    put32(header, std::uint32_t(height));
    header.insert(header.end(), { 8, 2, 0, 0, 0 });
    chunk(png, "IHDR", header);
    chunk(png, "IDAT", z);
    chunk(png, "IEND", {});
    std::FILE* file = std::fopen(path.c_str(), "wb");
    if (!file)
        return false;
    std::fwrite(png.data(), 1, png.size(), file);
    std::fclose(file);
    return true;
}

void printStats(std::uint32_t seed)
{
    OverworldConfig config;
    config.seed = seed;
    const TerrainModel model(config.seed, config.seaLevel);
    constexpr int kStep = 64;
    constexpr int kHalf = 96;  // 192 x 192 samples: 12288 blocks wide.
    std::vector<float> c, e, w, t, h;
    std::array<int, static_cast<std::size_t>(Biome::Count)> counts{};
    int total = 0, flooded = 0;
    for (int j = -kHalf; j < kHalf; ++j) {
        for (int i = -kHalf; i < kHalf; ++i) {
            const int x = i * kStep, z = j * kStep;
            const ColumnInfo info = describeColumn(model, x, z);
            c.push_back(info.climate.continentalness);
            e.push_back(info.climate.erosion);
            w.push_back(info.climate.weirdness);
            t.push_back(info.climate.temperature);
            h.push_back(info.climate.humidity);
            ++counts[static_cast<std::size_t>(info.biome)];
            flooded += info.flooded;
            ++total;
        }
    }
    const auto show = [](const char* name, std::vector<float>& v) {
        std::sort(v.begin(), v.end());
        const auto q = [&](double f) { return v[static_cast<std::size_t>(f * double(v.size() - 1))]; };
        double mean = 0, var = 0;
        for (float x : v)
            mean += x;
        mean /= double(v.size());
        for (float x : v)
            var += (x - mean) * (x - mean);
        std::printf("%-16s sd %.2f  p5 %+.2f p25 %+.2f p50 %+.2f p75 %+.2f p95 %+.2f\n", name, std::sqrt(var / double(v.size())), q(0.05),
                    q(0.25), q(0.5), q(0.75), q(0.95));
    };
    show("continentalness", c);
    show("erosion", e);
    show("weirdness", w);
    show("temperature", t);
    show("humidity", h);
    std::printf("under water: %.1f%%\n", 100.0 * flooded / total);
    std::vector<std::pair<int, std::size_t>> order;
    for (std::size_t i = 0; i < counts.size(); ++i)
        order.emplace_back(counts[i], i);
    std::sort(order.rbegin(), order.rend());
    for (const auto& [count, index] : order)
        std::printf("  %-16s %5.1f%%\n", biomeInfo(static_cast<Biome>(index)).name, 100.0 * count / total);
}

// A colour for the block with this name, for the pictures of generated terrain.
void blockColour(std::string_view name, std::uint8_t out[3])
{
    struct Entry {
        std::string_view key;
        std::uint8_t r, g, b;
    };
    static constexpr Entry kColours[] = {
        { "air", 150, 190, 235 },
        { "water", 40, 80, 190 },
        { "lava", 255, 110, 20 },
        { "bedrock", 30, 30, 30 },
        { "deepslate_coal", 20, 20, 20 },
        { "deepslate_iron", 200, 150, 110 },
        { "deepslate_copper", 210, 120, 70 },
        { "deepslate_gold", 255, 220, 40 },
        { "deepslate_diamond", 70, 240, 240 },
        { "deepslate_lapis", 40, 70, 220 },
        { "deepslate_redstone", 240, 20, 20 },
        { "deepslate", 70, 70, 76 },
        { "coal_ore", 15, 15, 15 },
        { "iron_ore", 230, 170, 130 },
        { "copper_ore", 230, 130, 70 },
        { "gold_ore", 255, 230, 60 },
        { "diamond_ore", 90, 255, 255 },
        { "lapis_ore", 50, 90, 240 },
        { "redstone_ore", 255, 30, 30 },
        { "stone", 125, 125, 125 },
        { "granite", 160, 110, 95 },
        { "diorite", 190, 190, 190 },
        { "andesite", 135, 135, 130 },
        { "tuff", 100, 100, 90 },
        { "dirt", 115, 80, 50 },
        { "grass", 90, 160, 60 },
        { "sand", 220, 205, 150 },
        { "gravel", 140, 135, 130 },
        { "snow", 245, 250, 255 },
        { "ice", 150, 190, 250 },
        { "packed_ice", 120, 160, 230 },
        { "clay", 150, 160, 180 },
        { "mud", 70, 55, 45 },
        { "wood", 100, 75, 40 },
        { "leaves", 40, 120, 40 },
        { "log", 100, 75, 40 },
        { "terracotta", 170, 100, 70 },
        { "calcite", 235, 235, 230 },
        { "podzol", 90, 65, 30 },
        { "cactus", 20, 120, 40 },
        { "sandstone", 210, 190, 130 },
        { "moss", 70, 130, 50 },
    };
    for (const Entry& entry : kColours) {
        if (name.find(entry.key) != std::string_view::npos) {
            out[0] = entry.r;
            out[1] = entry.g;
            out[2] = entry.b;
            return;
        }
    }
    out[0] = 200;
    out[1] = 0;
    out[2] = 200;
}

// terrain_preview --section <out.png> <seed> <z> <firstX> <pixelsWide> <bottomY> <topY>
// Generates the columns the section goes through and draws them from the side, one pixel per block.
int drawSection(int argc, char** argv)
{
    if (argc < 8) {
        std::fprintf(stderr, "usage: terrain_preview --section <out.png> <seed> <z> <firstX> <width> <bottomY> <topY>\n");
        return 1;
    }
    OverworldConfig config;
    config.seed = static_cast<std::uint32_t>(std::strtoul(argv[3], nullptr, 0));
    const int z = std::atoi(argv[4]);
    const int firstX = std::atoi(argv[5]);
    const int width = std::atoi(argv[6]);
    const int bottom = std::atoi(argv[7]);
    const int top = argc > 8 ? std::atoi(argv[8]) : 200;
    const int height = top - bottom + 1;

    VoxelWorld world;
    const auto start = std::chrono::steady_clock::now();
    WorldGenerationStats stats;
    int columns = 0;
    for (int cx = floorDiv(firstX, ChunkSize); cx <= floorDiv(firstX + width - 1, ChunkSize); ++cx) {
        stats += generateColumn(world, config, cx, floorDiv(z, ChunkSize));
        ++columns;
    }
    const double ms = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count();
    std::printf("%d columns, %.1f ms each, %zu sections, %zu trees, %zu ore blocks\n", columns, ms / columns, stats.chunksCreated,
                stats.treesCreated, stats.oreBlocks);

    std::vector<std::uint8_t> rgb(std::size_t(width) * std::size_t(height) * 3);
    for (int j = 0; j < height; ++j) {
        for (int i = 0; i < width; ++i) {
            const BlockId id = world.getBlock(firstX + i, top - j, z);
            std::uint8_t* pixel = &rgb[(std::size_t(j) * std::size_t(width) + std::size_t(i)) * 3];
            blockColour(blockDefinition(id).name, pixel);
            if (id == Air && top - j < config.seaLevel + 200) {
                const float t = float(j) / float(height);
                pixel[0] = std::uint8_t(120 + 60 * t);
                pixel[1] = std::uint8_t(170 + 40 * t);
                pixel[2] = std::uint8_t(235);
            }
        }
    }
    return writePng(argv[2], width, height, rgb) ? 0 : 1;
}

// terrain_preview --bench <seed> <columns>: the time to make columns, and what is in them.
int benchmark(int argc, char** argv)
{
    OverworldConfig config;
    config.seed = argc > 2 ? static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 0)) : kDefaultWorldSeed;
    const int side = argc > 3 ? std::atoi(argv[3]) : 12;
    VoxelWorld world;
    WorldGenerationStats total;
    std::vector<double> times;
    for (int cz = -side / 2; cz < side / 2; ++cz) {
        for (int cx = -side / 2; cx < side / 2; ++cx) {
            const auto start = std::chrono::steady_clock::now();
            total += generateColumn(world, config, cx * 5, cz * 5);
            times.push_back(std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count());
        }
    }
    // How much of the ground below the surface is hollow, by height, and how many ore blocks of each kind there are.
    {
        const TerrainModel& terrain = terrainModel(config);
        std::array<long, 16> hollow{}, solid{};
        std::array<long, 64> ores{};
        for (int cz = -side / 2; cz < side / 2; ++cz) {
            for (int cx = -side / 2; cx < side / 2; ++cx) {
                for (int lz = 0; lz < 16; ++lz) {
                    for (int lx = 0; lx < 16; ++lx) {
                        const int x = cx * 5 * 16 + lx, z = cz * 5 * 16 + lz;
                        const int top = terrain.topSolid(x, z);
                        for (int y = -63; y < top - 12 && y < 160; ++y) {
                            const BlockId id = world.getBlock(x, y, z);
                            const std::size_t band = std::size_t((y + 64) / 16);
                            const bool open = id == Air || id == Blocks::Water || id == Blocks::Lava;
                            (open ? hollow : solid)[band]++;
                            if (id < ores.size())
                                ores[id]++;
                        }
                    }
                }
            }
        }
        std::printf("hollow share by 16-block band from y=-64:");
        for (std::size_t b = 0; b < 14; ++b)
            std::printf(" %.1f%%", 100.0 * double(hollow[b]) / double(std::max(1L, hollow[b] + solid[b])));
        std::printf("\n");
        long below = 0;
        for (std::size_t b = 0; b < 14; ++b)
            below += hollow[b] + solid[b];
        std::printf("ore blocks per 100k underground:");
        for (BlockId id = Blocks::CoalOre; id <= Blocks::DeepRedstoneOre; ++id)
            std::printf(" %s=%.0f", std::string(blockDefinition(id).name).c_str(), 1e5 * double(ores[id]) / double(std::max(1L, below)));
        std::printf("\n");
    }
    std::sort(times.begin(), times.end());
    double sum = 0;
    for (double t : times)
        sum += t;
    std::printf("%zu columns: mean %.1f ms, median %.1f, p95 %.1f, max %.1f\n", times.size(), sum / double(times.size()),
                times[times.size() / 2], times[size_t(double(times.size()) * 0.95)], times.back());
    std::printf("sections %zu (%.1f per column), trees %zu, ore blocks %zu, cave blocks %zu\n", total.chunksCreated,
                double(total.chunksCreated) / double(times.size()), total.treesCreated, total.oreBlocks, total.caveBlocks);
    return 0;
}

}  // namespace

int main(int argc, char** argv)
{
    if (argc >= 2 && std::strcmp(argv[1], "--section") == 0)
        return drawSection(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "--bench") == 0)
        return benchmark(argc, argv);
    if (argc >= 2 && std::strcmp(argv[1], "--stats") == 0) {
        printStats(argc > 2 ? static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 0)) : kDefaultWorldSeed);
        return 0;
    }
    if (argc < 2) {
        std::fprintf(stderr, "usage: terrain_preview <out.png> [seed] [centerX] [centerZ] [blocksPerPixel] [pixels]\n");
        return 1;
    }
    const std::string path = argv[1];
    OverworldConfig config;
    config.seed = argc > 2 ? static_cast<std::uint32_t>(std::strtoul(argv[2], nullptr, 0)) : kDefaultWorldSeed;
    const int centerX = argc > 3 ? std::atoi(argv[3]) : 0;
    const int centerZ = argc > 4 ? std::atoi(argv[4]) : 0;
    const int step = argc > 5 ? std::max(1, std::atoi(argv[5])) : 8;
    const int size = argc > 6 ? std::max(16, std::atoi(argv[6])) : 512;
    const TerrainModel model(config.seed, config.seaLevel);

    std::vector<std::uint8_t> rgb(std::size_t(size) * std::size_t(size) * 3);
    for (int j = 0; j < size; ++j) {
        for (int i = 0; i < size; ++i) {
            const int x = centerX + (i - size / 2) * step;
            const int z = centerZ + (j - size / 2) * step;
            const ColumnInfo info = describeColumn(model, x, z);
            const BiomeInfo& biome = biomeInfo(info.biome);
            // Light from the north-west: the slope of the smooth height.
            const float dx = model.shape(x + step, z).height - model.shape(x - step, z).height;
            const float dz = model.shape(x, z + step).height - model.shape(x, z - step).height;
            float shade = 0.82f + 0.0035f * (info.top - 70) - 0.012f * (dx + dz) / float(std::max(1, step / 4));
            if (info.flooded)
                shade = 0.55f + 0.45f * std::clamp(float(info.top - 20) / 45.0f, 0.0f, 1.0f);
            shade = std::clamp(shade, 0.35f, 1.35f);
            std::uint8_t* pixel = &rgb[(std::size_t(j) * std::size_t(size) + std::size_t(i)) * 3];
            pixel[0] = std::uint8_t(std::clamp(biome.r * shade, 0.0f, 255.0f));
            pixel[1] = std::uint8_t(std::clamp(biome.g * shade, 0.0f, 255.0f));
            pixel[2] = std::uint8_t(std::clamp(biome.b * shade, 0.0f, 255.0f));
        }
    }
    if (!writePng(path, size, size, rgb)) {
        std::fprintf(stderr, "cannot write %s\n", path.c_str());
        return 1;
    }
    std::printf("wrote %s: %d x %d blocks around (%d, %d)\n", path.c_str(), size * step, size * step, centerX, centerZ);
    return 0;
}

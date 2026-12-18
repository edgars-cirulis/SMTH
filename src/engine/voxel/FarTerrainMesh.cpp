#include "FarTerrainMesh.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace Engine::Voxel {

namespace {

constexpr int kSamplesPerSide = kFarVerticesPerSide + 2;  // One more all around, for the normals.

struct Sample {
    float height = 0.0f;  // Where the surface is: the top of the highest block, or the water.
    SurfaceSample surface;
};

std::int16_t snorm16(float value)
{
    return static_cast<std::int16_t>(std::lround(std::clamp(value, -1.0f, 1.0f) * 32767.0f));
}

// A little variation per vertex, so that flat areas do not look like plastic.
float variation(int x, int z)
{
    std::uint32_t h = static_cast<std::uint32_t>(x) * 0x9e3779b1u ^ static_cast<std::uint32_t>(z) * 0x85ebca6bu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    return 0.94f + 0.12f * static_cast<float>(h & 0xffffu) / 65535.0f;
}

}  // namespace

FarTerrainMesh buildFarTerrainTile(const OverworldConfig& config, const FarPalette& palette, int tileX, int tileZ)
{
    const int firstX = tileX * kFarTileBlocks;
    const int firstZ = tileZ * kFarTileBlocks;

    // Samples for the vertices and the ring around them, indexed from (-1, -1).
    std::array<Sample, kSamplesPerSide * kSamplesPerSide> samples;
    for (int j = 0; j < kSamplesPerSide; ++j) {
        for (int i = 0; i < kSamplesPerSide; ++i) {
            Sample& sample = samples[static_cast<std::size_t>(j * kSamplesPerSide + i)];
            sample.surface = sampleSurface(config, firstX + (i - 1) * kFarCellBlocks, firstZ + (j - 1) * kFarCellBlocks);
            sample.height = sample.surface.flooded ? float(config.seaLevel) : float(sample.surface.height + 1);
        }
    }
    const auto at = [&](int i, int j) -> const Sample& { return samples[static_cast<std::size_t>((j + 1) * kSamplesPerSide + (i + 1))]; };

    FarTerrainMesh mesh;
    mesh.vertices.reserve(kFarVerticesPerSide * kFarVerticesPerSide);
    mesh.minY = std::numeric_limits<float>::max();
    mesh.maxY = std::numeric_limits<float>::lowest();

    for (int j = 0; j < kFarVerticesPerSide; ++j) {
        for (int i = 0; i < kFarVerticesPerSide; ++i) {
            const Sample& sample = at(i, j);
            FarTerrainVertex vertex;
            vertex.x = float(i * kFarCellBlocks);
            vertex.z = float(j * kFarCellBlocks);
            vertex.y = sample.height;

            // Slope from the neighbours, over two cells.
            const float dx = (at(i + 1, j).height - at(i - 1, j).height) / float(2 * kFarCellBlocks);
            const float dz = (at(i, j + 1).height - at(i, j - 1).height) / float(2 * kFarCellBlocks);
            const float length = std::sqrt(dx * dx + 1.0f + dz * dz);
            vertex.normalX = snorm16(-dx / length);
            vertex.normalZ = snorm16(-dz / length);

            const FarColor base = palette[std::min<std::size_t>(sample.surface.top, palette.size() - 1)];
            const float shade = variation(firstX + i * kFarCellBlocks, firstZ + j * kFarCellBlocks);
            const auto channel = [&](std::uint8_t value) {
                return static_cast<std::uint8_t>(std::clamp(static_cast<int>(std::lround(float(value) * shade)), 0, 255));
            };
            vertex.color[0] = channel(base.r);
            vertex.color[1] = channel(base.g);
            vertex.color[2] = channel(base.b);
            vertex.color[3] = sample.surface.flooded ? 0 : 255;

            mesh.minY = std::min(mesh.minY, vertex.y);
            mesh.maxY = std::max(mesh.maxY, vertex.y);
            mesh.vertices.push_back(vertex);
        }
    }

    mesh.indices.reserve(kFarCellsPerTile * kFarCellsPerTile * 6);
    for (int j = 0; j < kFarCellsPerTile; ++j) {
        for (int i = 0; i < kFarCellsPerTile; ++i) {
            const std::uint32_t a = static_cast<std::uint32_t>(j * kFarVerticesPerSide + i);
            const std::uint32_t b = a + 1;
            const std::uint32_t c = a + kFarVerticesPerSide;
            const std::uint32_t d = c + 1;
            // Split the cell along the diagonal that follows the terrain better.
            const bool flip = std::abs(mesh.vertices[a].y - mesh.vertices[d].y) > std::abs(mesh.vertices[b].y - mesh.vertices[c].y);
            if (flip)
                mesh.indices.insert(mesh.indices.end(), { a, c, b, b, c, d });
            else
                mesh.indices.insert(mesh.indices.end(), { a, c, d, a, d, b });
        }
    }
    return mesh;
}

}  // namespace Engine::Voxel

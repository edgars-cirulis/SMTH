// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/FarTerrainMesh.hpp"
#include "engine/voxel/VoxelWorld.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <cassert>
#include <cmath>
#include <cstring>
#include <iostream>
#include <utility>
#include <vector>

using namespace Engine::Voxel;

namespace {

FarPalette testPalette()
{
    FarPalette palette{};
    for (std::size_t id = 0; id < palette.size(); ++id)
        palette[id] = { static_cast<std::uint8_t>(20 + id * 7), static_cast<std::uint8_t>(40 + id * 5),
                        static_cast<std::uint8_t>(60 + id * 3) };
    return palette;
}

// Chunk columns around the world that hold lakes, and some that do not.
std::vector<std::pair<int, int>> chooseColumns(const OverworldConfig& config)
{
    std::vector<std::pair<int, int>> wet;
    std::vector<std::pair<int, int>> dry;
    for (int chunkZ = -60; chunkZ <= 60; chunkZ += 3) {
        for (int chunkX = -60; chunkX <= 60; chunkX += 3) {
            std::size_t flooded = 0;
            for (int i = 0; i < ChunkSize; ++i)
                flooded += sampleSurface(config, chunkX * ChunkSize + i, chunkZ * ChunkSize + i).flooded ? 1 : 0;
            if (flooded > 4 && flooded < ChunkSize - 2 && wet.size() < 8)
                wet.emplace_back(chunkX, chunkZ);
            else if (flooded == 0 && dry.size() < 4)
                dry.emplace_back(chunkX, chunkZ);
        }
    }
    assert(wet.size() >= 3 && dry.size() >= 3);
    wet.insert(wet.end(), dry.begin(), dry.end());
    return wet;
}

// The surface the far terrain draws must be the surface the chunks get.
void surfaceMatchesGeneratedColumns()
{
    const OverworldConfig config;
    std::size_t flooded = 0;
    std::size_t dry = 0;
    std::size_t openings = 0;
    for (const auto& [chunkX, chunkZ] : chooseColumns(config)) {
        VoxelWorld world;
        generateColumn(world, config, chunkX, chunkZ);
        for (int z = chunkZ * ChunkSize; z < (chunkZ + 1) * ChunkSize; ++z) {
            for (int x = chunkX * ChunkSize; x < (chunkX + 1) * ChunkSize; ++x) {
                const SurfaceSample surface = sampleSurface(config, x, z);
                // Trees stand on the surface and never replace it. Only a cave that opens to the sky
                // takes the surface away; those are left out of the far terrain on purpose.
                const BlockId found = world.getBlock(x, surface.height, z);
                if (found != surface.top) {
                    // Bare rock may hold a patch of andesite, granite, ore and the like; a cave
                    // that opens to the sky leaves air, water or lava.
                    const bool rockPatch =
                        surface.top == Blocks::Stone && found != Blocks::Grass && found != Blocks::Sand && found != Blocks::Snow;
                    assert(found == Air || found == Blocks::Water || found == Blocks::Lava || rockPatch);
                    openings += !rockPatch;
                    continue;
                }
                // Above the floor there is water exactly where the surface says it is flooded; a
                // floor one block under the sea has no water over it, and is not flooded.
                const BlockId above = world.getBlock(x, surface.height + 1, z);
                if (surface.flooded) {
                    assert(above == Blocks::Water);
                    assert(world.getBlock(x, config.seaLevel - 1, z) == Blocks::Water);
                    assert(world.getBlock(x, config.seaLevel, z) != Blocks::Water);
                    ++flooded;
                } else {
                    assert(above != Blocks::Water);
                    ++dry;
                }
            }
        }
    }
    assert(flooded > 100 && dry > 100);
    assert(openings * 50 < flooded + dry);  // Caves open to the sky now and then, not everywhere.
}

void tileShape()
{
    const OverworldConfig config;
    const FarPalette palette = testPalette();
    const FarTerrainMesh mesh = buildFarTerrainTile(config, palette, 3, -2);
    assert(mesh.vertices.size() == static_cast<std::size_t>(kFarVerticesPerSide * kFarVerticesPerSide));
    assert(mesh.indices.size() == static_cast<std::size_t>(kFarCellsPerTile * kFarCellsPerTile * 6));
    for (const std::uint32_t index : mesh.indices)
        assert(index < mesh.vertices.size());
    // Two triangles per cell, none empty.
    for (std::size_t i = 0; i < mesh.indices.size(); i += 3)
        assert(mesh.indices[i] != mesh.indices[i + 1] && mesh.indices[i + 1] != mesh.indices[i + 2] &&
               mesh.indices[i] != mesh.indices[i + 2]);

    float lowest = 1e9f;
    float highest = -1e9f;
    for (int j = 0; j < kFarVerticesPerSide; ++j) {
        for (int i = 0; i < kFarVerticesPerSide; ++i) {
            const FarTerrainVertex& v = mesh.vertices[static_cast<std::size_t>(j * kFarVerticesPerSide + i)];
            assert(v.x == float(i * kFarCellBlocks) && v.z == float(j * kFarCellBlocks));
            const SurfaceSample surface =
                sampleSurface(config, 3 * kFarTileBlocks + i * kFarCellBlocks, -2 * kFarTileBlocks + j * kFarCellBlocks);
            assert(v.y == (surface.flooded ? float(config.seaLevel) : float(surface.height + 1)));
            assert(v.color[3] == (surface.flooded ? 0 : 255));
            const float nx = float(v.normalX) / 32767.0f;
            const float nz = float(v.normalZ) / 32767.0f;
            assert(nx * nx + nz * nz <= 1.0001f);  // So that y can be rebuilt, and is positive.
            lowest = std::min(lowest, v.y);
            highest = std::max(highest, v.y);
        }
    }
    assert(mesh.minY == lowest && mesh.maxY == highest);
}

// Tiles that touch must agree on the shared edge, or there would be cracks and seams.
void neighboursAgreeOnEdges()
{
    const OverworldConfig config;
    const FarPalette palette = testPalette();
    for (const auto& [tileX, tileZ] : { std::pair{ 0, 0 }, { -1, 0 }, { 5, -3 }, { -8, 7 } }) {
        const FarTerrainMesh left = buildFarTerrainTile(config, palette, tileX, tileZ);
        const FarTerrainMesh right = buildFarTerrainTile(config, palette, tileX + 1, tileZ);
        const FarTerrainMesh below = buildFarTerrainTile(config, palette, tileX, tileZ + 1);
        for (int k = 0; k < kFarVerticesPerSide; ++k) {
            const FarTerrainVertex& a = left.vertices[static_cast<std::size_t>(k * kFarVerticesPerSide + kFarCellsPerTile)];
            const FarTerrainVertex& b = right.vertices[static_cast<std::size_t>(k * kFarVerticesPerSide)];
            assert(a.y == b.y && std::memcmp(a.color, b.color, 4) == 0 && a.normalX == b.normalX && a.normalZ == b.normalZ);
            const FarTerrainVertex& c = left.vertices[static_cast<std::size_t>(kFarCellsPerTile * kFarVerticesPerSide + k)];
            const FarTerrainVertex& d = below.vertices[static_cast<std::size_t>(k)];
            assert(c.y == d.y && std::memcmp(c.color, d.color, 4) == 0 && c.normalX == d.normalX && c.normalZ == d.normalZ);
        }
    }
}

void deterministic()
{
    const OverworldConfig config;
    const FarPalette palette = testPalette();
    const FarTerrainMesh a = buildFarTerrainTile(config, palette, -12, 9);
    const FarTerrainMesh b = buildFarTerrainTile(config, palette, -12, 9);
    assert(a.vertices.size() == b.vertices.size() &&
           std::memcmp(a.vertices.data(), b.vertices.data(), a.vertices.size() * sizeof(FarTerrainVertex)) == 0);
    assert(a.indices == b.indices);
}

}  // namespace

int main()
{
    surfaceMatchesGeneratedColumns();
    tileShape();
    neighboursAgreeOnEdges();
    deterministic();
    std::cout << "far_terrain_smoke: ok\n";
    return 0;
}

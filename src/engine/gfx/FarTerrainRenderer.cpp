#include "FarTerrainRenderer.hpp"

#include "TgaImage.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <algorithm>
#include <cmath>
#include <span>
#include <vector>

namespace Engine::Gfx {

namespace {

// How far the tiles reach, in chunks, at least; more where the view distance is large.
constexpr int kFarChunks = 40;
constexpr int kFarChunksBeyondView = 16;
constexpr int kMaxFarChunks = 64;
// Tiles built per frame. Each takes a fraction of a millisecond.
constexpr int kTilesPerFrame = 4;
// Tiles stay while they are within this much further than they reach.
constexpr int kKeepMarginBlocks = 2 * Voxel::kFarTileBlocks;

int floorDivide(int value, int divisor)
{
    int quotient = value / divisor;
    if ((value % divisor != 0) && ((value < 0) != (divisor < 0)))
        --quotient;
    return quotient;
}

float srgbToLinear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

std::uint8_t linearToSrgb8(float c)
{
    c = std::clamp(c, 0.0f, 1.0f);
    const float encoded = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(encoded * 255.0f));
}

// The average colour of the top face of each block, from the base colour atlas. Averaged in
// linear light, stored as sRGB bytes like the vertex colours.
Voxel::FarPalette makePalette()
{
    using namespace Voxel;
    const RgbaImage atlas = loadTga("assets/textures/voxel_atlas_basecolor.tga");
    FarPalette palette{};
    for (BlockId id = 1; id < palette.size(); ++id) {
        const std::uint32_t tile = static_cast<std::uint32_t>(blockDefinition(id).top);
        const std::uint32_t originX = (tile % kAtlasColumns) * kAtlasCellSize + kAtlasGutter;
        const std::uint32_t originY = (tile / kAtlasColumns) * kAtlasCellSize + kAtlasGutter;
        float sum[3] = { 0.0f, 0.0f, 0.0f };
        for (std::uint32_t y = 0; y < kAtlasTileSize; ++y) {
            for (std::uint32_t x = 0; x < kAtlasTileSize; ++x) {
                const std::size_t texel = (static_cast<std::size_t>(originY + y) * atlas.width + originX + x) * 4;
                for (int channel = 0; channel < 3; ++channel)
                    sum[channel] += srgbToLinear(float(atlas.pixels[texel + static_cast<std::size_t>(channel)]) / 255.0f);
            }
        }
        const float count = float(kAtlasTileSize * kAtlasTileSize);
        palette[id] = { linearToSrgb8(sum[0] / count), linearToSrgb8(sum[1] / count), linearToSrgb8(sum[2] / count) };
    }
    return palette;
}

}  // namespace

FarTerrainRenderer::FarTerrainRenderer(VulkanContext& context, Uploader& uploader, MeshArena& arena, const GraphicsSettings& settings)
    : context(context), uploader(uploader), arena(arena), viewBlocks(settings.viewDistanceChunks * Voxel::ChunkSize)
{
    if (settings.farTerrain) {
        const int chunks = std::min(std::max(kFarChunks, settings.viewDistanceChunks + kFarChunksBeyondView), kMaxFarChunks);
        farBlocks = chunks * Voxel::ChunkSize;
        palette = makePalette();
    }
}

void FarTerrainRenderer::clear()
{
    for (const auto& [key, tile] : tiles)
        arena.release(tile.block);
    tiles.clear();
}

void FarTerrainRenderer::update(const Voxel::OverworldConfig& config, Voxel::Int3 originChunk)
{
    if (!enabled())
        return;
    // Another world has other terrain.
    if (!seeded || seed != config.seed) {
        clear();
        seed = config.seed;
        seeded = true;
    }

    constexpr int kTile = Voxel::kFarTileBlocks;
    const float centerX = float(originChunk.x * Voxel::ChunkSize + Voxel::ChunkSize / 2);
    const float centerZ = float(originChunk.z * Voxel::ChunkSize + Voxel::ChunkSize / 2);
    const int reachTiles = (farBlocks + kKeepMarginBlocks) / kTile + 1;
    const int firstX = floorDivide(static_cast<int>(centerX), kTile) - reachTiles;
    const int firstZ = floorDivide(static_cast<int>(centerZ), kTile) - reachTiles;

    struct Wanted {
        Key key;
        float distance;
    };
    std::vector<Wanted> missing;
    const auto distanceTo = [&](const Key& key) {
        const float minX = float(key.x * kTile);
        const float minZ = float(key.z * kTile);
        const float dx = std::max({ minX - centerX, 0.0f, centerX - (minX + kTile) });
        const float dz = std::max({ minZ - centerZ, 0.0f, centerZ - (minZ + kTile) });
        return std::hypot(dx, dz);
    };
    for (int z = firstZ; z <= firstZ + 2 * reachTiles; ++z) {
        for (int x = firstX; x <= firstX + 2 * reachTiles; ++x) {
            const Key key{ x, z };
            const float distance = distanceTo(key);
            if (distance <= float(farBlocks) && !tiles.contains(key))
                missing.push_back({ key, distance });
        }
    }
    std::sort(missing.begin(), missing.end(), [](const Wanted& a, const Wanted& b) { return a.distance < b.distance; });
    for (std::size_t i = 0; i < missing.size() && i < static_cast<std::size_t>(kTilesPerFrame); ++i)
        build(config, missing[i].key);

    for (auto it = tiles.begin(); it != tiles.end();) {
        if (distanceTo(it->first) > float(farBlocks + kKeepMarginBlocks)) {
            arena.release(it->second.block);
            it = tiles.erase(it);
        } else {
            ++it;
        }
    }
    uploader.submit();
}

void FarTerrainRenderer::build(const Voxel::OverworldConfig& config, const Key& key)
{
    const Voxel::FarTerrainMesh mesh = Voxel::buildFarTerrainTile(config, palette, key.x, key.z);
    const std::span<const std::byte> vertices = std::as_bytes(std::span(mesh.vertices));
    const std::span<const std::byte> indices = std::as_bytes(std::span(mesh.indices));

    Tile tile;
    tile.block = arena.allocate(vertices.size() + indices.size());
    tile.vertexBytes = vertices.size();
    tile.indexCount = static_cast<std::uint32_t>(mesh.indices.size());
    tile.minY = mesh.minY;
    tile.maxY = mesh.maxY;
    const VkBuffer buffer = arena.buffer(tile.block.page);
    uploader.toBuffer(buffer, tile.block.offset, vertices);
    uploader.toBuffer(buffer, tile.block.offset + tile.vertexBytes, indices);
    tiles.emplace(key, tile);
}

void FarTerrainRenderer::draw(VkCommandBuffer cmd,
                              VkPipelineLayout layout,
                              const Render::Frustum& frustum,
                              Voxel::Int3 originChunk,
                              int completeRadiusChunks)
{
    counters = {};
    counters.tiles = tiles.size();
    if (!enabled())
        return;

    constexpr float kTile = float(Voxel::kFarTileBlocks);
    // The chunks that are all there, relative to the render origin. Nothing at all is an empty
    // rectangle, which no tile is inside and no fragment is in.
    const bool anyChunks = completeRadiusChunks >= 0;
    const float rectMin = anyChunks ? float(-completeRadiusChunks * Voxel::ChunkSize) : 0.0f;
    const float rectMax = anyChunks ? float((completeRadiusChunks + 1) * Voxel::ChunkSize) : 0.0f;

    for (const auto& [key, tile] : tiles) {
        counters.bytes += static_cast<std::size_t>(tile.block.size);
        const float x = float(key.x * Voxel::kFarTileBlocks - originChunk.x * Voxel::ChunkSize);
        const float z = float(key.z * Voxel::kFarTileBlocks - originChunk.z * Voxel::ChunkSize);
        // The chunks draw all of it.
        if (x >= rectMin && x + kTile <= rectMax && z >= rectMin && z + kTile <= rectMax)
            continue;
        if (!frustum.intersects({ x, tile.minY, z }, { x + kTile, tile.maxY, z + kTile }))
            continue;

        const VkBuffer buffer = arena.buffer(tile.block.page);
        const VkDeviceSize vertexOffset = tile.block.offset;
        vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &vertexOffset);
        vkCmdBindIndexBuffer(cmd, buffer, tile.block.offset + tile.vertexBytes, VK_INDEX_TYPE_UINT32);
        const Render::FarPush push{ .loadedRect = { rectMin, rectMin, rectMax, rectMax }, .tileOffset = { x, z } };
        vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(push), &push);
        vkCmdDrawIndexed(cmd, tile.indexCount, 1, 0, 0, 0);
        ++counters.drawn;
    }
}

}  // namespace Engine::Gfx

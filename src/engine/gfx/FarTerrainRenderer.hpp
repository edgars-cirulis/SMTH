#pragma once

#include "MeshArena.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/Frustum.hpp"
#include "engine/voxel/FarTerrainMesh.hpp"
#include "engine/voxel/VoxelTypes.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <cstdint>
#include <unordered_map>

namespace Engine::Gfx {

// Terrain beyond the loaded chunks: coarse height-field tiles built from the world generator's
// noise (see FarTerrainMesh.hpp), drawn with their own simple shader. The chunks draw everything
// within the view distance; the tiles fill the rest out to a fixed distance, so that the world does
// not end at the edge of the loaded area. The tiles also exist under the loaded chunks, and the
// shader discards what the finished chunks cover, so that the terrain that is still being loaded
// shows as tiles instead of as a hole.
class FarTerrainRenderer {
   public:
    struct Stats {
        std::size_t tiles = 0;
        std::size_t drawn = 0;
        std::size_t bytes = 0;
    };

    FarTerrainRenderer(VulkanContext& context, Uploader& uploader, MeshArena& arena, const GraphicsSettings& settings);

    // False when far_terrain is off or the view distance already reaches as far.
    bool enabled() const noexcept { return farBlocks > viewBlocks; }
    // How far the tiles reach, or the loaded distance where they are off. In blocks.
    float visibleBlocks() const noexcept { return float(enabled() ? farBlocks : viewBlocks); }
    float loadedBlocks() const noexcept { return float(viewBlocks); }

    // Builds the tiles that are missing, nearest first, and drops the ones that are far out of
    // reach. Records uploads and submits them, so call it before the frame is recorded.
    void update(const Voxel::OverworldConfig& config, Voxel::Int3 originChunk);
    // Draws the tiles that are in view, except where the chunks within completeRadiusChunks of
    // the origin (-1 for none) are drawn. The caller has bound the pipeline and the frame set.
    void draw(VkCommandBuffer cmd,
              VkPipelineLayout layout,
              const Render::Frustum& frustum,
              Voxel::Int3 originChunk,
              int completeRadiusChunks);

    const Stats& stats() const noexcept { return counters; }

   private:
    struct Tile {
        MeshArena::Block block;
        VkDeviceSize vertexBytes = 0;
        std::uint32_t indexCount = 0;
        float minY = 0.0f;
        float maxY = 0.0f;
    };
    struct Key {
        int x = 0;
        int z = 0;
        friend bool operator==(const Key&, const Key&) = default;
    };
    struct KeyHash {
        std::size_t operator()(const Key& key) const noexcept
        {
            return static_cast<std::size_t>(static_cast<std::uint32_t>(key.x) * 73856093u ^ static_cast<std::uint32_t>(key.z) * 19349663u);
        }
    };

    void build(const Voxel::OverworldConfig& config, const Key& key);
    void clear();

    VulkanContext& context;
    Uploader& uploader;
    MeshArena& arena;
    int viewBlocks = 0;
    int farBlocks = 0;
    Voxel::FarPalette palette{};
    std::unordered_map<Key, Tile, KeyHash> tiles;
    std::uint32_t seed = 0;
    bool seeded = false;
    Stats counters;
};

}  // namespace Engine::Gfx

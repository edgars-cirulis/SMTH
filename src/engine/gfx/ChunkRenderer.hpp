#pragma once

#include "MeshArena.hpp"
#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/DiagnosticsOverlay.hpp"
#include "engine/render/Frustum.hpp"
#include "engine/render/ShadowCascades.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <span>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace Engine::Gfx {

// What can be drawn from a frame's lists: the solid faces the camera sees, its
// water, and for each shadow cascade the solid faces that can shadow it.
enum class DrawList : std::uint32_t {
    Visible,
    Water,
    Cascade0,
    Cascade1,
    Cascade2,
    Cascade3,
    Count,
};
static_assert(static_cast<std::uint32_t>(DrawList::Count) == 2 + Render::kShadowCascadeCount);

constexpr DrawList cascadeList(std::uint32_t cascade)
{
    return static_cast<DrawList>(static_cast<std::uint32_t>(DrawList::Cascade0) + cascade);
}

// Keeps one GPU mesh per non-empty chunk in step with the ChunkManager and
// draws them. All meshes share a few big buffers (MeshArena). Each frame the
// chunks to draw are collected into lists, and every list is one multi-draw
// call per buffer.
class ChunkRenderer {
   public:
    ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world, const GraphicsSettings& settings);

    // Meshes and uploads everything that is loaded, blocking until done.
    // Throws if that fails or yields no geometry.
    void uploadAll();
    // Streams chunks around centerChunk, uploads finished meshes and queues
    // new mesh jobs.
    void update(Voxel::Int3 centerChunk);
    // Places the resident chunks relative to originChunk and culls them against
    // the camera. Call once per frame, before the lists are built.
    void prepareFrame(Voxel::Int3 originChunk, const Render::Frustum& camera);
    // Fills the lists of frame slot `slot`. cascadeViewProj has one matrix per
    // shadow cascade; chunks that cannot shadow a cascade stay out of its list.
    void buildDrawLists(std::uint32_t slot, std::span<const glm::mat4> cascadeViewProj);

    // Draws a list built for `slot`. The pipeline must read the packed vertex
    // in binding 0 and the per-draw chunk offset in binding 1.
    void draw(VkCommandBuffer cmd, std::uint32_t slot, DrawList list) const;

    const std::vector<Render::Aabb>& bounds() const noexcept { return residentBounds; }
    const Render::GeometryStats& stats() const noexcept { return geometry; }
    // The buffers the meshes live in; the distant terrain shares them.
    MeshArena& meshArena() noexcept { return arena; }
    // How many chunks out from the centre every column of the terrain is meshed, in a square, or
    // -1 if not even the middle one is. Within it the distant terrain has nothing to add.
    int completeRadiusChunks() const noexcept { return completeRadius; }
    // Negative if nothing is resident.
    float nearestDistance(const glm::vec3& position) const;

   private:
    struct ChunkMesh {
        MeshArena::Block block;
        std::uint32_t firstVertex = 0;  // In vertices from the start of the page.
        std::uint32_t firstIndex = 0;   // In indices from the start of the page.
        std::uint32_t firstWaterIndex = 0;
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t waterIndexCount = 0;
        glm::vec3 boundsMin{};  // Chunk-local.
        glm::vec3 boundsMax{};
        std::uint64_t revisionToken = 0;
    };
    struct Resident {
        const ChunkMesh* mesh;
        glm::vec4 offset;  // Relative to the render origin.
        Render::Aabb box;  // Same space.
        bool visible;
    };
    // Consecutive draws of one list that read from the same page.
    struct Run {
        std::uint32_t page;
        std::uint32_t first;  // Index into the frame's commands.
        std::uint32_t count;
    };
    struct FrameDraws {
        Buffer commands;   // VkDrawIndexedIndirectCommand, one per draw.
        Buffer instances;  // glm::vec4 chunk offset, indexed by the command's first instance.
        std::size_t capacity = 0;
        std::array<std::vector<Run>, static_cast<std::size_t>(DrawList::Count)> runs;
    };

    // Returns how many mesh jobs had failed.
    std::size_t uploadCompletedMeshes();
    int findCompleteRadius(Voxel::Int3 centerChunk) const;
    ChunkMesh upload(const Voxel::VoxelMeshData& data);
    void remove(Voxel::Int3 coord);
    void reserve(FrameDraws& frame, std::size_t entries);

    VulkanContext& context;
    Uploader& uploader;
    Voxel::ChunkManager& world;
    int viewDistanceChunks;
    MeshArena arena;
    std::unordered_map<Voxel::Int3, ChunkMesh, Voxel::Int3Hash> meshes;
    // Chunks that have a mesh built from them, empty or not. An edit makes a chunk dirty again
    // but it stays here, since what is on screen is still a mesh of it.
    std::unordered_set<Voxel::Int3, Voxel::Int3Hash> meshed;
    int completeRadius = -1;
    std::array<FrameDraws, kFramesInFlight> frames;

    // Rebuilt by prepareFrame() and buildDrawLists().
    std::vector<Resident> residents;
    std::vector<Render::Aabb> residentBounds;
    std::vector<VkDrawIndexedIndirectCommand> commandScratch;
    std::vector<glm::vec4> instanceScratch;
    Render::GeometryStats geometry;
};

}  // namespace Engine::Gfx

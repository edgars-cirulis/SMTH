#pragma once

#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/render/DiagnosticsOverlay.hpp"
#include "engine/render/Frustum.hpp"
#include "engine/render/ShadowCascades.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <cstddef>
#include <glm/glm.hpp>
#include <unordered_map>
#include <vector>

namespace Engine::Gfx {

// Keeps one GPU mesh per non-empty chunk in step with the ChunkManager and
// draws them.
class ChunkRenderer {
   public:
    ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world);

    // Meshes and uploads everything that is loaded, blocking until done.
    // Throws if that fails or yields no geometry.
    void uploadAll();
    // Streams chunks around centerChunk, uploads finished meshes and queues
    // new mesh jobs.
    void update(Voxel::Int3 centerChunk);
    // Places the resident chunks relative to originChunk and culls them.
    // Call once per frame, before the queries and draws below.
    void prepareFrame(Voxel::Int3 originChunk, const Render::Frustum& camera);

    // Draws the chunks that are visible to the camera.
    void drawVisible(VkCommandBuffer cmd, VkPipelineLayout layout) const;
    // Draws the translucent faces (water) of the visible chunks. Needs a
    // pipeline with blending and without depth writes.
    void drawVisibleWater(VkCommandBuffer cmd, VkPipelineLayout layout) const;
    // Draws every resident chunk's solid faces: casters outside the view still
    // cast into it. Water casts no shadow.
    void drawAll(VkCommandBuffer cmd, VkPipelineLayout layout) const;

    const std::vector<Render::Aabb>& bounds() const noexcept { return residentBounds; }
    const Render::GeometryStats& stats() const noexcept { return geometry; }
    // Negative if nothing is resident.
    float nearestDistance(const glm::vec3& position) const;

   private:
    struct ChunkMesh {
        Buffer buffer;  // Vertices, then the solid indices, then the water indices.
        VkDeviceSize indexOffset = 0;
        VkDeviceSize waterIndexOffset = 0;
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t waterIndexCount = 0;
        glm::vec3 boundsMin{};  // Chunk-local.
        glm::vec3 boundsMax{};
        std::uint64_t revisionToken = 0;
    };
    struct Draw {
        const ChunkMesh* mesh;
        glm::vec4 offset;
        bool visible;
    };

    // Returns how many mesh jobs had failed.
    std::size_t uploadCompletedMeshes();
    ChunkMesh upload(const Voxel::VoxelMeshData& data);
    void remove(Voxel::Int3 coord);
    void draw(VkCommandBuffer cmd, VkPipelineLayout layout, const Draw& item, bool water) const;

    VulkanContext& context;
    Uploader& uploader;
    Voxel::ChunkManager& world;
    std::unordered_map<Voxel::Int3, ChunkMesh, Voxel::Int3Hash> meshes;

    // Rebuilt by prepareFrame().
    std::vector<Draw> draws;
    std::vector<Render::Aabb> residentBounds;
    Render::GeometryStats geometry;
};

}  // namespace Engine::Gfx

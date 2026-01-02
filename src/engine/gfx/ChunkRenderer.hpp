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
#include "engine/voxel/ChunkVisibility.hpp"

#include <array>
#include <cstddef>
#include <glm/glm.hpp>
#include <span>
#include <unordered_map>
#include <vector>

namespace Engine::Gfx {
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

class ChunkRenderer {
   public:
    ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world, const GraphicsSettings& settings);

    void uploadAll();
    void update(Voxel::Int3 centerChunk);
    void prepareFrame(Voxel::Int3 originChunk, const Render::Frustum& camera, const glm::vec3& eye);
    void buildDrawLists(std::uint32_t slot,
                        std::span<const glm::mat4> cascadeViewProj,
                        std::uint32_t redrawCascades,
                        const glm::vec3& towardsSun);

    void draw(VkCommandBuffer cmd, std::uint32_t slot, DrawList list) const;

    void setCaveCulling(bool enabled) noexcept { caveCulling = enabled; }
    bool caveCullingEnabled() const noexcept { return caveCulling; }

    const std::vector<Render::Aabb>& bounds() const noexcept { return residentBounds; }
    const Render::GeometryStats& stats() const noexcept { return geometry; }
    float nearestDistance(const glm::vec3& position) const;

   private:
    struct ChunkMesh {
        MeshArena::Block block;
        std::uint32_t firstVertex = 0;
        std::uint32_t firstIndex = 0;
        std::uint32_t firstWaterIndex = 0;
        std::array<std::uint32_t, Voxel::kFaceGroups + 1> groupStart{};
        std::uint32_t vertexCount = 0;
        std::uint32_t indexCount = 0;
        std::uint32_t waterIndexCount = 0;
        glm::vec3 boundsMin{};
        glm::vec3 boundsMax{};
        std::uint64_t revisionToken = 0;
    };
    struct Resident {
        const ChunkMesh* mesh;
        glm::vec4 offset;
        Render::Aabb box;
        float distanceSquared;
        bool visible;
        std::uint8_t cameraGroups;
    };
    struct Run {
        std::uint32_t page;
        std::uint32_t first;
        std::uint32_t count;
    };
    struct FrameDraws {
        Buffer commands;
        Buffer instances;
        std::size_t capacity = 0;
        std::array<std::vector<Run>, static_cast<std::size_t>(DrawList::Count)> runs;
    };

    std::size_t uploadCompletedMeshes(std::size_t maxResults = 8);
    ChunkMesh upload(const Voxel::VoxelMeshData& data);
    void remove(Voxel::Int3 coord);
    void reserve(FrameDraws& frame, std::size_t entries);

    VulkanContext& context;
    Uploader& uploader;
    Voxel::ChunkManager& world;
    int viewDistanceChunks;
    bool caveCulling;
    MeshArena arena;
    std::unordered_map<Voxel::Int3, ChunkMesh, Voxel::Int3Hash> meshes;
    std::array<FrameDraws, kFramesInFlight> frames;
    Voxel::ChunkVisibilityGraph visibility;

    std::vector<Resident> residents;
    std::vector<Render::Aabb> residentBounds;
    std::vector<VkDrawIndexedIndirectCommand> commandScratch;
    std::vector<glm::vec4> instanceScratch;
    std::vector<std::uint8_t> membershipScratch;
    std::vector<std::uint8_t> visibleDrawsScratch;
    std::vector<std::uint8_t> shadowDrawsScratch;
    std::vector<std::uint32_t> countScratch;
    std::vector<std::uint32_t> nextScratch;
    Render::GeometryStats geometry;
};
}

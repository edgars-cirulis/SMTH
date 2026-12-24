#pragma once

#include "MeshArena.hpp"
#include "Resources.hpp"
#include "Uploader.hpp"
#include "VulkanContext.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/DiagnosticsOverlay.hpp"
#include "engine/render/FaceCulling.hpp"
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
    Solid,
    Cutout,
    Water,
    FirstShadowSolid,
    FirstShadowCutout = FirstShadowSolid + Render::kShadowCascadeCount,
    Count = FirstShadowCutout + Render::kShadowCascadeCount,
};
inline constexpr std::size_t kDrawListCount = static_cast<std::size_t>(DrawList::Count);

constexpr DrawList shadowSolidList(std::uint32_t cascade)
{
    return static_cast<DrawList>(static_cast<std::uint32_t>(DrawList::FirstShadowSolid) + cascade);
}

constexpr DrawList shadowCutoutList(std::uint32_t cascade)
{
    return static_cast<DrawList>(static_cast<std::uint32_t>(DrawList::FirstShadowCutout) + cascade);
}

class ChunkRenderer {
   public:
    ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world, const GraphicsSettings& settings);

    void update(Voxel::Int3 centerChunk, bool hurry);
    void prepareFrame(Voxel::Int3 originChunk, const Render::Frustum& camera, const glm::vec3& eye);
    void buildDrawLists(std::uint32_t slot,
                        std::span<const glm::mat4> cascadeViewProj,
                        std::uint32_t redrawCascades,
                        const glm::vec3& towardsSun);

    void collectLamps(const glm::vec3& eye, Render::LampSelection& lamps) const;
    bool hasDraws(std::uint32_t slot, DrawList list) const noexcept { return !frames[slot].runs[static_cast<std::size_t>(list)].empty(); }
    void draw(VkCommandBuffer cmd, std::uint32_t slot, DrawList list) const;

    void setCaveCulling(bool enabled) noexcept { caveCulling = enabled; }

    void clear();

    const std::vector<Render::Aabb>& bounds() const noexcept { return residentBounds; }
    const Render::GeometryStats& stats() const noexcept { return geometry; }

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
        std::vector<Render::Lamp> lamps;
        std::uint64_t revisionToken = 0;
    };
    struct Resident {
        const ChunkMesh* mesh;
        glm::vec4 offset;
        Render::Aabb box;
        bool visible;
        std::uint8_t cameraGroups;
    };
    struct UploadCount {
        std::size_t uploaded = 0;
        std::size_t failed = 0;
    };
    struct DrawItem {
        std::uint32_t resident;
        Render::IndexRange indices;
    };
    struct Order {
        float distanceSquared;
        std::uint32_t resident;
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
        std::array<std::vector<Run>, kDrawListCount> runs;
    };

    UploadCount uploadCompletedMeshes(std::span<const Voxel::ChunkMeshBuildResult> results);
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
    std::vector<Order> nearestFirst;
    std::array<std::vector<DrawItem>, kDrawListCount> drawItems;
    std::vector<Render::Aabb> residentBounds;
    std::vector<VkDrawIndexedIndirectCommand> commandScratch;
    std::vector<glm::vec4> instanceScratch;
    Render::GeometryStats geometry;
};
}

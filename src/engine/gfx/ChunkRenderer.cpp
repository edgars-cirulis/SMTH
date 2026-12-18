#include "ChunkRenderer.hpp"

#include "engine/core/Log.hpp"
#include "engine/render/ShaderInterface.hpp"

#include <algorithm>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace Engine::Gfx {

using Voxel::Int3;

ChunkRenderer::ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world)
    : context(context), uploader(uploader), world(world)
{}

void ChunkRenderer::uploadAll()
{
    world.scheduleDirtyMeshes(std::numeric_limits<std::size_t>::max());
    world.waitForMeshingIdle();
    if (uploadCompletedMeshes() != 0 || meshes.empty())
        throw std::runtime_error("Unable to build the chunk meshes of the starter world");
    uploader.submit();
}

void ChunkRenderer::update(Int3 centerChunk)
{
    const Voxel::ChunkStreamingStats streaming = world.updateStreaming(centerChunk, Voxel::DefaultViewDistanceChunks, 8);
    // Unload first, so that a buffer is never retired in the frame that fills it.
    for (const Int3 coord : streaming.unloadedChunks)
        remove(coord);
    uploadCompletedMeshes();
    world.scheduleDirtyMeshes(32);
    uploader.submit();
}

std::size_t ChunkRenderer::uploadCompletedMeshes()
{
    std::size_t failures = 0;
    for (const Voxel::ChunkMeshBuildResult& result : world.takeCompletedMeshResults()) {
        // A failed chunk stays dirty, so it is meshed again later.
        if (!result.buildSucceeded) {
            logInfo("Meshing failed for chunk ({}, {}, {})", result.coordinate.x, result.coordinate.y, result.coordinate.z);
            ++failures;
            continue;
        }
        // Stale results are dropped; the newer revision is still dirty.
        if (!world.markMeshUploaded(result))
            continue;

        const auto existing = meshes.find(result.coordinate);
        if (existing != meshes.end() && existing->second.revisionToken == result.revisionToken)
            continue;
        remove(result.coordinate);
        if (result.mesh.empty())
            continue;

        ChunkMesh mesh = upload(result.mesh);
        mesh.revisionToken = result.revisionToken;
        meshes.emplace(result.coordinate, std::move(mesh));
    }
    return failures;
}

ChunkRenderer::ChunkMesh ChunkRenderer::upload(const Voxel::VoxelMeshData& data)
{
    const std::span<const std::byte> vertices = std::as_bytes(std::span(data.vertices));
    const std::span<const std::byte> indices = std::as_bytes(std::span(data.indices));
    const std::span<const std::byte> waterIndices = std::as_bytes(std::span(data.waterIndices));

    ChunkMesh mesh;
    mesh.indexOffset = vertices.size();
    mesh.vertexCount = static_cast<std::uint32_t>(data.vertices.size());
    mesh.indexCount = static_cast<std::uint32_t>(data.indices.size());
    mesh.waterIndexOffset = mesh.indexOffset + indices.size();
    mesh.waterIndexCount = static_cast<std::uint32_t>(data.waterIndices.size());
    mesh.buffer = Buffer(context.deviceRef(), vertices.size() + indices.size() + waterIndices.size(),
                         VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                         VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    uploader.toBuffer(mesh.buffer.handle(), 0, vertices);
    if (!indices.empty())
        uploader.toBuffer(mesh.buffer.handle(), mesh.indexOffset, indices);
    if (!waterIndices.empty())
        uploader.toBuffer(mesh.buffer.handle(), mesh.waterIndexOffset, waterIndices);

    mesh.boundsMin = glm::vec3(std::numeric_limits<float>::max());
    mesh.boundsMax = glm::vec3(std::numeric_limits<float>::lowest());
    for (const Voxel::VoxelVertex& vertex : data.vertices) {
        const glm::vec3 position{ vertex.position.x, vertex.position.y, vertex.position.z };
        mesh.boundsMin = glm::min(mesh.boundsMin, position);
        mesh.boundsMax = glm::max(mesh.boundsMax, position);
    }
    return mesh;
}

void ChunkRenderer::remove(Int3 coord)
{
    const auto found = meshes.find(coord);
    if (found == meshes.end())
        return;
    context.retire(std::move(found->second.buffer));
    meshes.erase(found);
}

void ChunkRenderer::prepareFrame(Int3 originChunk, const Render::Frustum& camera)
{
    draws.clear();
    residentBounds.clear();
    geometry = {};

    for (const auto& [coord, mesh] : meshes) {
        const glm::vec3 offset =
            glm::vec3(float(coord.x - originChunk.x), float(coord.y), float(coord.z - originChunk.z)) * float(Voxel::ChunkSize);
        const Render::Aabb box{ mesh.boundsMin + offset, mesh.boundsMax + offset };
        const bool visible = world.isChunkRenderable(coord) && camera.intersects(box.min, box.max);
        draws.push_back({ &mesh, glm::vec4(offset, 0.0f), visible });
        residentBounds.push_back(box);

        const std::size_t triangles = (mesh.indexCount + mesh.waterIndexCount) / 3;
        ++geometry.residentChunks;
        geometry.residentTriangles += triangles;
        geometry.residentVertices += mesh.vertexCount;
        geometry.residentBytes += mesh.buffer.size();
        if (visible) {
            ++geometry.visibleChunks;
            geometry.visibleTriangles += triangles;
            geometry.visibleVertices += mesh.vertexCount;
        }
    }
}

void ChunkRenderer::draw(VkCommandBuffer cmd, VkPipelineLayout layout, const Draw& item, bool water) const
{
    const ChunkMesh& mesh = *item.mesh;
    const std::uint32_t count = water ? mesh.waterIndexCount : mesh.indexCount;
    if (count == 0)
        return;
    const VkBuffer buffer = mesh.buffer.handle();
    const VkDeviceSize vertexOffset = 0;
    vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &vertexOffset);
    vkCmdBindIndexBuffer(cmd, buffer, water ? mesh.waterIndexOffset : mesh.indexOffset, VK_INDEX_TYPE_UINT32);
    vkCmdPushConstants(cmd, layout, VK_SHADER_STAGE_VERTEX_BIT, offsetof(Render::VoxelPush, chunkOffset), sizeof(item.offset),
                       &item.offset);
    vkCmdDrawIndexed(cmd, count, 1, 0, 0, 0);
}

void ChunkRenderer::drawVisible(VkCommandBuffer cmd, VkPipelineLayout layout) const
{
    for (const Draw& item : draws) {
        if (item.visible)
            draw(cmd, layout, item, false);
    }
}

void ChunkRenderer::drawVisibleWater(VkCommandBuffer cmd, VkPipelineLayout layout) const
{
    for (const Draw& item : draws) {
        if (item.visible)
            draw(cmd, layout, item, true);
    }
}

void ChunkRenderer::drawAll(VkCommandBuffer cmd, VkPipelineLayout layout) const
{
    for (const Draw& item : draws)
        draw(cmd, layout, item, false);
}

float ChunkRenderer::nearestDistance(const glm::vec3& position) const
{
    // To the bounds rather than the centre, so that standing inside is zero.
    float nearest = -1.0f;
    for (const Render::Aabb& box : residentBounds) {
        const float distance = glm::distance(position, glm::clamp(position, box.min, box.max));
        if (nearest < 0.0f || distance < nearest)
            nearest = distance;
    }
    return nearest;
}

}  // namespace Engine::Gfx

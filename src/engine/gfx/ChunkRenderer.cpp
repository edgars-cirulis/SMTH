#include "ChunkRenderer.hpp"

#include "engine/core/Log.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <algorithm>
#include <bit>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace Engine::Gfx {

using Voxel::Int3;

namespace {
constexpr std::size_t kListCount = static_cast<std::size_t>(DrawList::Count);
static_assert(kListCount <= 8, "The membership of a chunk in the lists is kept in one byte");
// Terrain columns generated per frame: a column costs a few milliseconds, and 13 new ones come into
// range at once when the player crosses a column border.
constexpr std::size_t kColumnsPerFrame = 4;
constexpr VkMemoryPropertyFlags kHostMemory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
}  // namespace

ChunkRenderer::ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world, const GraphicsSettings& settings)
    : context(context), uploader(uploader), world(world), viewDistanceChunks(settings.viewDistanceChunks), arena(context)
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
    arena.collect();
    const Voxel::ChunkStreamingStats streaming = world.updateStreaming(centerChunk, viewDistanceChunks, kColumnsPerFrame);
    for (const Int3 coord : streaming.unloadedChunks) {
        remove(coord);
        meshed.erase(coord);
    }
    uploadCompletedMeshes();
    completeRadius = findCompleteRadius(centerChunk);
    world.scheduleDirtyMeshes(32);
    uploader.submit();
}

int ChunkRenderer::findCompleteRadius(Int3 centerChunk) const
{
    // Past the world border there are no chunks to wait for.
    constexpr int kBorderChunks = Voxel::WorldBorderBlocks / Voxel::ChunkSize;
    const auto columnComplete = [&](int x, int z) {
        if (std::abs(x) > kBorderChunks || std::abs(z) > kBorderChunks)
            return true;
        const int top = world.terrainTopChunk(x, z);
        if (top < Voxel::TerrainMinChunkY)
            return false;
        for (int y = Voxel::TerrainMinChunkY; y <= top; ++y)
            if (!meshed.contains({ x, y, z }))
                return false;
        return true;
    };

    int radius = -1;
    for (int r = 0; r <= viewDistanceChunks; ++r) {
        // The ring of columns at exactly r chunks, in the square sense.
        for (int i = -r; i <= r; ++i) {
            const bool edge = std::abs(i) == r;
            if (!columnComplete(centerChunk.x + i, centerChunk.z - r) || !columnComplete(centerChunk.x + i, centerChunk.z + r))
                return radius;
            if (!edge && (!columnComplete(centerChunk.x - r, centerChunk.z + i) || !columnComplete(centerChunk.x + r, centerChunk.z + i)))
                return radius;
        }
        radius = r;
    }
    return radius;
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
        meshed.insert(result.coordinate);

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
    std::vector<Voxel::PackedVoxelVertex> packed;
    packed.reserve(data.vertices.size());
    ChunkMesh mesh;
    mesh.boundsMin = glm::vec3(std::numeric_limits<float>::max());
    mesh.boundsMax = glm::vec3(std::numeric_limits<float>::lowest());
    for (const Voxel::VoxelVertex& vertex : data.vertices) {
        packed.push_back(Voxel::packVertex(vertex));
        const glm::vec3 position{ vertex.position.x, vertex.position.y, vertex.position.z };
        mesh.boundsMin = glm::min(mesh.boundsMin, position);
        mesh.boundsMax = glm::max(mesh.boundsMax, position);
    }

    const std::span<const std::byte> vertices = std::as_bytes(std::span(packed));
    const std::span<const std::byte> indices = std::as_bytes(std::span(data.indices));
    const std::span<const std::byte> waterIndices = std::as_bytes(std::span(data.waterIndices));

    // Vertices, then the solid indices, then the water indices, in one block.
    mesh.block = arena.allocate(vertices.size() + indices.size() + waterIndices.size());
    const VkDeviceSize vertexBytes = vertices.size();
    mesh.vertexCount = static_cast<std::uint32_t>(packed.size());
    mesh.indexCount = static_cast<std::uint32_t>(data.indices.size());
    mesh.waterIndexCount = static_cast<std::uint32_t>(data.waterIndices.size());
    // The block starts on a multiple of 16 and the vertices are 8 bytes, so both divisions are exact.
    mesh.firstVertex = static_cast<std::uint32_t>(mesh.block.offset / sizeof(Voxel::PackedVoxelVertex));
    mesh.firstIndex = static_cast<std::uint32_t>((mesh.block.offset + vertexBytes) / sizeof(std::uint32_t));
    mesh.firstWaterIndex = mesh.firstIndex + mesh.indexCount;

    const VkBuffer buffer = arena.buffer(mesh.block.page);
    uploader.toBuffer(buffer, mesh.block.offset, vertices);
    if (!indices.empty())
        uploader.toBuffer(buffer, mesh.block.offset + vertexBytes, indices);
    if (!waterIndices.empty())
        uploader.toBuffer(buffer, mesh.block.offset + vertexBytes + indices.size(), waterIndices);
    return mesh;
}

void ChunkRenderer::remove(Int3 coord)
{
    const auto found = meshes.find(coord);
    if (found == meshes.end())
        return;
    arena.release(found->second.block);
    meshes.erase(found);
}

void ChunkRenderer::prepareFrame(Int3 originChunk, const Render::Frustum& camera)
{
    residents.clear();
    residentBounds.clear();
    geometry = {};

    for (const auto& [coord, mesh] : meshes) {
        const glm::vec3 offset =
            glm::vec3(float(coord.x - originChunk.x), float(coord.y), float(coord.z - originChunk.z)) * float(Voxel::ChunkSize);
        const Render::Aabb box{ mesh.boundsMin + offset, mesh.boundsMax + offset };
        const bool visible = world.isChunkRenderable(coord) && camera.intersects(box.min, box.max);
        residents.push_back({ &mesh, glm::vec4(offset, 0.0f), box, visible });
        residentBounds.push_back(box);

        const std::size_t triangles = (mesh.indexCount + mesh.waterIndexCount) / 3;
        ++geometry.residentChunks;
        geometry.residentTriangles += triangles;
        geometry.residentVertices += mesh.vertexCount;
        if (visible) {
            ++geometry.visibleChunks;
            geometry.visibleTriangles += triangles;
            geometry.visibleVertices += mesh.vertexCount;
        }
    }
    geometry.residentBytes = static_cast<std::size_t>(arena.usedBytes());
    geometry.arenaBytes = static_cast<std::size_t>(arena.capacityBytes());
    geometry.arenaPages = arena.pageCount();
}

void ChunkRenderer::reserve(FrameDraws& frame, std::size_t entries)
{
    if (frame.capacity >= entries)
        return;
    const std::size_t capacity = std::max<std::size_t>({ entries, frame.capacity * 2, 1024 });
    // The slot's last frame is finished, but retiring costs nothing and stays correct if that changes.
    if (frame.commands.handle())
        context.retire(std::move(frame.commands));
    if (frame.instances.handle())
        context.retire(std::move(frame.instances));
    frame.commands =
        Buffer(context.deviceRef(), capacity * sizeof(VkDrawIndexedIndirectCommand), VK_BUFFER_USAGE_INDIRECT_BUFFER_BIT, kHostMemory);
    frame.instances = Buffer(context.deviceRef(), capacity * sizeof(glm::vec4), VK_BUFFER_USAGE_VERTEX_BUFFER_BIT, kHostMemory);
    frame.capacity = capacity;
    context.name(frame.commands.handle(), "chunk draw commands");
    context.name(frame.instances.handle(), "chunk draw offsets");
}

void ChunkRenderer::buildDrawLists(std::uint32_t slot, std::span<const glm::mat4> cascadeViewProj)
{
    FrameDraws& frame = frames[slot];

    // Which lists each chunk belongs to, one bit per list.
    std::vector<std::uint8_t> membership(residents.size(), 0);
    std::size_t entries = 0;
    for (std::size_t i = 0; i < residents.size(); ++i) {
        const Resident& resident = residents[i];
        const ChunkMesh& mesh = *resident.mesh;
        std::uint8_t bits = 0;
        if (resident.visible && mesh.indexCount > 0)
            bits |= 1u << static_cast<unsigned>(DrawList::Visible);
        if (resident.visible && mesh.waterIndexCount > 0)
            bits |= 1u << static_cast<unsigned>(DrawList::Water);
        if (mesh.indexCount > 0) {
            for (std::uint32_t cascade = 0; cascade < cascadeViewProj.size() && cascade < Render::kShadowCascadeCount; ++cascade) {
                if (Render::cascadeNeedsCaster(cascadeViewProj[cascade], resident.box))
                    bits |= 1u << static_cast<unsigned>(cascadeList(cascade));
            }
        }
        membership[i] = bits;
        entries += static_cast<std::size_t>(std::popcount(bits));
    }

    reserve(frame, entries);
    commandScratch.clear();
    instanceScratch.clear();
    commandScratch.reserve(entries);
    instanceScratch.reserve(entries);

    geometry.visibleDraws = geometry.waterDraws = geometry.shadowDraws = 0;
    for (std::size_t list = 0; list < kListCount; ++list) {
        std::vector<Run>& runs = frame.runs[list];
        runs.clear();
        const bool water = list == static_cast<std::size_t>(DrawList::Water);
        // One run per page, so that a page's buffers are bound once per list.
        for (std::uint32_t page = 0; page < arena.pageSlots(); ++page) {
            if (!arena.hasPage(page))
                continue;
            const std::uint32_t first = static_cast<std::uint32_t>(commandScratch.size());
            for (std::size_t i = 0; i < residents.size(); ++i) {
                if (!(membership[i] & (1u << list)))
                    continue;
                const Resident& resident = residents[i];
                const ChunkMesh& mesh = *resident.mesh;
                if (mesh.block.page != page)
                    continue;
                commandScratch.push_back({ .indexCount = water ? mesh.waterIndexCount : mesh.indexCount,
                                           .instanceCount = 1,
                                           .firstIndex = water ? mesh.firstWaterIndex : mesh.firstIndex,
                                           .vertexOffset = static_cast<std::int32_t>(mesh.firstVertex),
                                           .firstInstance = static_cast<std::uint32_t>(commandScratch.size()) });
                instanceScratch.push_back(resident.offset);
            }
            const std::uint32_t count = static_cast<std::uint32_t>(commandScratch.size()) - first;
            if (count > 0)
                runs.push_back({ page, first, count });
        }
        std::size_t drawn = 0;
        for (const Run& run : runs)
            drawn += run.count;
        if (list == static_cast<std::size_t>(DrawList::Visible))
            geometry.visibleDraws = drawn;
        else if (water)
            geometry.waterDraws = drawn;
        else
            geometry.shadowDraws += drawn;
    }

    if (!commandScratch.empty()) {
        frame.commands.write(commandScratch.data(), commandScratch.size() * sizeof(VkDrawIndexedIndirectCommand));
        frame.instances.write(instanceScratch.data(), instanceScratch.size() * sizeof(glm::vec4));
    }
}

void ChunkRenderer::draw(VkCommandBuffer cmd, std::uint32_t slot, DrawList list) const
{
    const FrameDraws& frame = frames[slot];
    const std::vector<Run>& runs = frame.runs[static_cast<std::size_t>(list)];
    if (runs.empty())
        return;

    const VkDeviceSize zero = 0;
    const VkBuffer instances = frame.instances.handle();
    vkCmdBindVertexBuffers(cmd, 1, 1, &instances, &zero);

    const bool indirect = context.multiDrawIndirect();
    const std::uint32_t perCall = indirect ? std::max<std::uint32_t>(1, context.limits().maxDrawIndirectCount) : 1;
    for (const Run& run : runs) {
        const VkBuffer buffer = arena.buffer(run.page);
        vkCmdBindVertexBuffers(cmd, 0, 1, &buffer, &zero);
        vkCmdBindIndexBuffer(cmd, buffer, 0, VK_INDEX_TYPE_UINT32);
        if (indirect) {
            for (std::uint32_t done = 0; done < run.count; done += perCall) {
                const std::uint32_t count = std::min(perCall, run.count - done);
                vkCmdDrawIndexedIndirect(cmd, frame.commands.handle(), (run.first + done) * sizeof(VkDrawIndexedIndirectCommand), count,
                                         sizeof(VkDrawIndexedIndirectCommand));
            }
        } else {
            // Without multi-draw the same commands are issued one by one.
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i) {
                const VkDrawIndexedIndirectCommand& command = commandScratch[i];
                vkCmdDrawIndexed(cmd, command.indexCount, command.instanceCount, command.firstIndex, command.vertexOffset,
                                 command.firstInstance);
            }
        }
    }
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

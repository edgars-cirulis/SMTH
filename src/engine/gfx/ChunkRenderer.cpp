#include "ChunkRenderer.hpp"

#include "engine/core/Log.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>
#include <limits>
#include <span>
#include <stdexcept>
#include <utility>

namespace Engine::Gfx {
using Voxel::Int3;

namespace {
struct Pace {
    std::size_t columns;
    std::size_t uploads;
    std::size_t results;
    std::size_t outstandingJobs;
};
constexpr Pace kPlayingPace{ .columns = 4, .uploads = 8, .results = 48, .outstandingJobs = 64 };
constexpr Pace kLoadingPace{ .columns = 24, .uploads = 96, .results = 400, .outstandingJobs = 256 };
constexpr int kKeepMargin = 4;
constexpr float kPlantRange = 112.0f;
constexpr VkMemoryPropertyFlags kHostMemory = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
}

ChunkRenderer::ChunkRenderer(VulkanContext& context, Uploader& uploader, Voxel::ChunkManager& world, const GraphicsSettings& settings)
    : context(context)
    , uploader(uploader)
    , world(world)
    , viewDistanceChunks(settings.viewDistanceChunks)
    , caveCulling(settings.caveCulling)
    , arena(context)
    , visibility(settings.viewDistanceChunks + kKeepMargin)
{}

void ChunkRenderer::update(Int3 centerChunk, bool hurry)
{
    const Pace& pace = hurry ? kLoadingPace : kPlayingPace;
    arena.collect();
    const Voxel::ChunkStreamingStats streaming = world.updateStreaming(centerChunk, viewDistanceChunks, pace.columns);
    for (const Int3 coord : streaming.unloadedChunks) {
        remove(coord);
        visibility.erase(coord);
    }
    for (std::size_t taken = 0, uploaded = 0; taken < pace.results && uploaded < pace.uploads;) {
        const std::vector<Voxel::ChunkMeshBuildResult> results = world.takeCompletedMeshResults(pace.uploads - uploaded);
        if (results.empty())
            break;
        taken += results.size();
        uploaded += uploadCompletedMeshes(results).uploaded;
    }
    const std::size_t outstanding = world.outstandingMeshJobs();
    if (outstanding < pace.outstandingJobs)
        world.scheduleDirtyMeshes(pace.outstandingJobs - outstanding);
    uploader.submit();
}

ChunkRenderer::UploadCount ChunkRenderer::uploadCompletedMeshes(std::span<const Voxel::ChunkMeshBuildResult> results)
{
    UploadCount count;
    for (const Voxel::ChunkMeshBuildResult& result : results) {
        if (!result.buildSucceeded) {
            logWarning("Meshing failed for chunk ({}, {}, {})", result.coordinate.x, result.coordinate.y, result.coordinate.z);
            ++count.failed;
            continue;
        }
        if (!world.markMeshUploaded(result))
            continue;

        visibility.set(result.coordinate, result.mesh.visibility);

        const auto existing = meshes.find(result.coordinate);
        if (existing != meshes.end() && existing->second.revisionToken == result.revisionToken)
            continue;
        remove(result.coordinate);
        if (result.mesh.empty())
            continue;

        ChunkMesh mesh = upload(result.mesh);
        mesh.revisionToken = result.revisionToken;
        meshes.emplace(result.coordinate, mesh);
        ++count.uploaded;
    }
    return count;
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

    mesh.block = arena.allocate(vertices.size() + indices.size() + waterIndices.size());
    const VkDeviceSize vertexBytes = vertices.size();
    mesh.vertexCount = static_cast<std::uint32_t>(packed.size());
    mesh.indexCount = static_cast<std::uint32_t>(data.indices.size());
    mesh.waterIndexCount = static_cast<std::uint32_t>(data.waterIndices.size());
    mesh.firstVertex = static_cast<std::uint32_t>(mesh.block.offset / sizeof(Voxel::PackedVoxelVertex));
    mesh.firstIndex = static_cast<std::uint32_t>((mesh.block.offset + vertexBytes) / sizeof(std::uint32_t));
    mesh.firstWaterIndex = mesh.firstIndex + mesh.indexCount;
    mesh.groupStart = data.groupStart;
    for (const Voxel::LampSpot& lamp : data.lamps)
        mesh.lamps.push_back({ { lamp.position.x, lamp.position.y, lamp.position.z }, lamp.burning });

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

void ChunkRenderer::clear()
{
    for (const auto& [coord, mesh] : meshes)
        arena.release(mesh.block);
    meshes.clear();
    visibility = Voxel::ChunkVisibilityGraph(viewDistanceChunks + kKeepMargin);
}

void ChunkRenderer::prepareFrame(Int3 originChunk, const Render::Frustum& camera, const glm::vec3& eye)
{
    residents.clear();
    residentBounds.clear();
    nearestFirst.clear();
    geometry = {};
    residents.reserve(meshes.size());
    residentBounds.reserve(meshes.size());
    nearestFirst.reserve(meshes.size());

    const Voxel::ChunkManager::StreamArea area = world.streamArea();

    const auto floorChunk = [](float blocks) { return static_cast<int>(std::floor(blocks / float(Voxel::ChunkSize))); };
    const Int3 cameraChunk{ originChunk.x + floorChunk(eye.x), floorChunk(eye.y), originChunk.z + floorChunk(eye.z) };
    const bool culling =
        caveCulling && cameraChunk.y >= Voxel::WorldMinChunkY && cameraChunk.y <= Voxel::WorldMaxChunkY && area.contains(cameraChunk);
    if (culling) {
        const float size = float(Voxel::ChunkSize);
        visibility.search(cameraChunk, [&](Int3 coord) {
            if (!area.contains(coord))
                return false;
            const glm::vec3 low(float(coord.x - originChunk.x) * size, float(coord.y) * size, float(coord.z - originChunk.z) * size);
            return camera.intersects(low, low + glm::vec3(size));
        });
    }

    for (const auto& [coord, mesh] : meshes) {
        const glm::vec3 offset =
            glm::vec3(float(coord.x - originChunk.x), float(coord.y), float(coord.z - originChunk.z)) * float(Voxel::ChunkSize);
        const Render::Aabb box{ mesh.boundsMin + offset, mesh.boundsMax + offset };
        const bool inView = area.contains(coord) && camera.intersects(box.min, box.max);
        const bool hidden = inView && culling && !visibility.reached(coord);
        const bool visible = inView && !hidden;
        const glm::vec3 toMiddle = (box.min + box.max) * 0.5f - eye;
        const float distanceSquared = glm::dot(toMiddle, toMiddle);
        std::uint8_t groups = Render::groupsFacing(box, eye);
        if (distanceSquared > kPlantRange * kPlantRange)
            groups = static_cast<std::uint8_t>(groups & ~(1u << Voxel::kPlantGroup));
        nearestFirst.push_back({ distanceSquared, static_cast<std::uint32_t>(residents.size()) });
        residents.push_back({ &mesh, glm::vec4(offset, 0.0f), box, visible, groups });
        residentBounds.push_back(box);

        const std::size_t triangles = (mesh.indexCount + mesh.waterIndexCount) / 3;
        ++geometry.residentChunks;
        geometry.residentTriangles += triangles;
        geometry.residentVertices += mesh.vertexCount;
        if (visible) {
            ++geometry.visibleChunks;
            geometry.visibleVertices += mesh.vertexCount;
        } else if (hidden) {
            ++geometry.occludedChunks;
        }
    }
    std::sort(nearestFirst.begin(), nearestFirst.end(),
              [](const Order& a, const Order& b) { return a.distanceSquared < b.distanceSquared; });
    geometry.residentBytes = static_cast<std::size_t>(arena.usedBytes());
    geometry.arenaBytes = static_cast<std::size_t>(arena.capacityBytes());
    geometry.arenaPages = arena.pageCount();
}

void ChunkRenderer::reserve(FrameDraws& frame, std::size_t entries)
{
    if (frame.capacity >= entries)
        return;
    const std::size_t capacity = std::max<std::size_t>({ entries, frame.capacity * 2, 1024 });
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

void ChunkRenderer::buildDrawLists(std::uint32_t slot,
                                   std::span<const glm::mat4> cascadeViewProj,
                                   std::uint32_t redrawCascades,
                                   const glm::vec3& towardsSun)
{
    FrameDraws& frame = frames[slot];
    const std::uint8_t shadowGroups = Render::groupsLitBy(towardsSun);
    const std::uint32_t cascades = std::min<std::uint32_t>(Render::kShadowCascadeCount, static_cast<std::uint32_t>(cascadeViewProj.size()));

    for (std::vector<DrawItem>& items : drawItems)
        items.clear();
    std::array<Render::IndexRange, Render::kMaxIndexRanges> ranges;
    const auto add = [&](DrawList list, std::uint32_t resident, std::uint8_t groups) {
        const ChunkMesh& mesh = *residents[resident].mesh;
        const std::size_t count = Render::rangesOf(mesh.firstIndex, mesh.groupStart, groups, ranges);
        std::uint32_t indices = 0;
        for (std::size_t r = 0; r < count; ++r) {
            drawItems[static_cast<std::size_t>(list)].push_back({ resident, ranges[r] });
            indices += ranges[r].count;
        }
        return indices;
    };

    for (const Order& order : nearestFirst) {
        const Resident& resident = residents[order.resident];
        const ChunkMesh& mesh = *resident.mesh;
        if (mesh.indexCount == 0)
            continue;
        if (resident.visible) {
            const std::uint32_t drawn = add(DrawList::Solid, order.resident, resident.cameraGroups & Voxel::kSolidGroups) +
                                        add(DrawList::Cutout, order.resident, resident.cameraGroups & Voxel::kCutoutGroups);
            geometry.visibleTriangles += drawn / 3;
            geometry.culledTriangles += (mesh.indexCount - drawn) / 3;
        }
        for (std::uint32_t cascade = 0; cascade < cascades; ++cascade) {
            if ((redrawCascades & (1u << cascade)) == 0 || !Render::cascadeNeedsCaster(cascadeViewProj[cascade], resident.box))
                continue;
            add(shadowSolidList(cascade), order.resident, shadowGroups & Voxel::kSolidGroups);
            add(shadowCutoutList(cascade), order.resident, shadowGroups & Voxel::kCutoutGroups);
        }
    }
    for (auto order = nearestFirst.rbegin(); order != nearestFirst.rend(); ++order) {
        const Resident& resident = residents[order->resident];
        const ChunkMesh& mesh = *resident.mesh;
        if (!resident.visible || mesh.waterIndexCount == 0)
            continue;
        drawItems[static_cast<std::size_t>(DrawList::Water)].push_back({ order->resident, { mesh.firstWaterIndex, mesh.waterIndexCount } });
        geometry.visibleTriangles += mesh.waterIndexCount / 3;
    }

    commandScratch.clear();
    instanceScratch.clear();
    for (std::size_t list = 0; list < kDrawListCount; ++list) {
        std::vector<Run>& runs = frame.runs[list];
        runs.clear();
        const std::vector<DrawItem>& items = drawItems[list];
        for (std::uint32_t page = 0; page < arena.pageSlots() && !items.empty(); ++page) {
            const auto first = static_cast<std::uint32_t>(commandScratch.size());
            for (const DrawItem& item : items) {
                const Resident& resident = residents[item.resident];
                if (resident.mesh->block.page != page)
                    continue;
                commandScratch.push_back({ .indexCount = item.indices.count,
                                           .instanceCount = 1,
                                           .firstIndex = item.indices.first,
                                           .vertexOffset = static_cast<std::int32_t>(resident.mesh->firstVertex),
                                           .firstInstance = static_cast<std::uint32_t>(instanceScratch.size()) });
                instanceScratch.push_back(resident.offset);
            }
            if (const auto count = static_cast<std::uint32_t>(commandScratch.size()) - first; count > 0)
                runs.push_back({ page, first, count });
        }
    }
    const auto drawsIn = [this](DrawList list) { return drawItems[static_cast<std::size_t>(list)].size(); };
    geometry.visibleDraws = drawsIn(DrawList::Solid) + drawsIn(DrawList::Cutout);
    geometry.waterDraws = drawsIn(DrawList::Water);
    geometry.shadowDraws = 0;
    for (std::uint32_t cascade = 0; cascade < cascades; ++cascade)
        geometry.shadowDraws += drawsIn(shadowSolidList(cascade)) + drawsIn(shadowCutoutList(cascade));

    reserve(frame, commandScratch.size());
    if (!commandScratch.empty()) {
        frame.commands.write(commandScratch.data(), commandScratch.size() * sizeof(VkDrawIndexedIndirectCommand));
        frame.instances.write(instanceScratch.data(), instanceScratch.size() * sizeof(glm::vec4));
    }
}

void ChunkRenderer::collectLamps(const glm::vec3& eye, Render::LampSelection& lamps) const
{
    for (const Resident& resident : residents) {
        for (const Render::Lamp& lamp : resident.mesh->lamps)
            lamps.add({ lamp.position + glm::vec3(resident.offset), lamp.burning }, eye);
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
            for (std::uint32_t i = run.first; i < run.first + run.count; ++i) {
                const VkDrawIndexedIndirectCommand& command = commandScratch[i];
                vkCmdDrawIndexed(cmd, command.indexCount, command.instanceCount, command.firstIndex, command.vertexOffset,
                                 command.firstInstance);
            }
        }
    }
}
}

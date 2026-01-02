#include "ChunkRenderer.hpp"

#include "engine/core/Log.hpp"
#include "engine/render/FaceCulling.hpp"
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
constexpr std::size_t kListCount = static_cast<std::size_t>(DrawList::Count);
static_assert(kListCount <= 8, "The membership of a chunk in the lists is kept in one byte");
constexpr std::size_t kColumnsPerFrame = 4;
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

void ChunkRenderer::uploadAll()
{
    world.scheduleDirtyMeshes(std::numeric_limits<std::size_t>::max());
    world.waitForMeshingIdle();
    if (uploadCompletedMeshes(std::numeric_limits<std::size_t>::max()) != 0 || meshes.empty())
        throw std::runtime_error("Unable to build the chunk meshes of the starter world");
    uploader.submit();
}

void ChunkRenderer::update(Int3 centerChunk)
{
    arena.collect();
    const Voxel::ChunkStreamingStats streaming = world.updateStreaming(centerChunk, viewDistanceChunks, kColumnsPerFrame);
    for (const Int3 coord : streaming.unloadedChunks) {
        remove(coord);
        visibility.erase(coord);
    }
    if (streaming.failedColumns != 0)
        logInfo("{} terrain column(s) failed; retry is delayed", streaming.failedColumns);
    uploadCompletedMeshes(8);
    constexpr std::size_t kMaxOutstandingMeshJobs = 32;
    const std::size_t outstanding = world.outstandingMeshJobs();
    if (outstanding < kMaxOutstandingMeshJobs)
        world.scheduleDirtyMeshes(kMaxOutstandingMeshJobs - outstanding);
    uploader.submit();
}

std::size_t ChunkRenderer::uploadCompletedMeshes(std::size_t maxResults)
{
    std::size_t failures = 0;
    for (const Voxel::ChunkMeshBuildResult& result : world.takeCompletedMeshResults(maxResults)) {
        if (!result.buildSucceeded) {
            logInfo("Meshing failed for chunk ({}, {}, {})", result.coordinate.x, result.coordinate.y, result.coordinate.z);
            ++failures;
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

    mesh.block = arena.allocate(vertices.size() + indices.size() + waterIndices.size());
    const VkDeviceSize vertexBytes = vertices.size();
    mesh.vertexCount = static_cast<std::uint32_t>(packed.size());
    mesh.indexCount = static_cast<std::uint32_t>(data.indices.size());
    mesh.waterIndexCount = static_cast<std::uint32_t>(data.waterIndices.size());
    mesh.firstVertex = static_cast<std::uint32_t>(mesh.block.offset / sizeof(Voxel::PackedVoxelVertex));
    mesh.firstIndex = static_cast<std::uint32_t>((mesh.block.offset + vertexBytes) / sizeof(std::uint32_t));
    mesh.firstWaterIndex = mesh.firstIndex + mesh.indexCount;
    mesh.groupStart = data.groupStart;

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

void ChunkRenderer::prepareFrame(Int3 originChunk, const Render::Frustum& camera, const glm::vec3& eye)
{
    residents.clear();
    residentBounds.clear();
    geometry = {};
    residents.reserve(meshes.size());
    residentBounds.reserve(meshes.size());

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
        residents.push_back({ &mesh, glm::vec4(offset, 0.0f), box, distanceSquared, visible, groups });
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
    std::sort(residents.begin(), residents.end(),
              [](const Resident& a, const Resident& b) { return a.distanceSquared < b.distanceSquared; });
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
    std::array<Render::IndexRange, Render::kMaxIndexRanges> ranges;

    std::vector<std::uint8_t>& membership = membershipScratch;
    membership.assign(residents.size(), 0);
    std::vector<std::uint8_t>& visibleDraws = visibleDrawsScratch;
    std::vector<std::uint8_t>& shadowDraws = shadowDrawsScratch;
    visibleDraws.assign(residents.size(), 0);
    shadowDraws.assign(residents.size(), 0);
    const auto commandsInList = [&](std::size_t list, std::size_t resident) -> std::size_t {
        if (list == static_cast<std::size_t>(DrawList::Water))
            return 1;
        return list == static_cast<std::size_t>(DrawList::Visible) ? visibleDraws[resident] : shadowDraws[resident];
    };
    std::size_t entries = 0;
    for (std::size_t i = 0; i < residents.size(); ++i) {
        const Resident& resident = residents[i];
        const ChunkMesh& mesh = *resident.mesh;
        std::uint8_t bits = 0;
        if (resident.visible && mesh.indexCount > 0) {
            const std::size_t count = Render::solidRanges(mesh.firstIndex, mesh.groupStart, resident.cameraGroups, ranges);
            visibleDraws[i] = static_cast<std::uint8_t>(count);
            if (count > 0)
                bits |= 1u << static_cast<unsigned>(DrawList::Visible);
            std::size_t drawn = 0;
            for (std::size_t r = 0; r < count; ++r)
                drawn += ranges[r].count;
            geometry.visibleTriangles += drawn / 3;
            geometry.culledTriangles += (mesh.indexCount - drawn) / 3;
        }
        if (resident.visible && mesh.waterIndexCount > 0) {
            bits |= 1u << static_cast<unsigned>(DrawList::Water);
            geometry.visibleTriangles += mesh.waterIndexCount / 3;
        }
        if (mesh.indexCount > 0) {
            const std::size_t count = Render::solidRanges(mesh.firstIndex, mesh.groupStart, shadowGroups, ranges);
            shadowDraws[i] = static_cast<std::uint8_t>(count);
            if (count > 0) {
                for (std::uint32_t cascade = 0; cascade < cascadeViewProj.size() && cascade < Render::kShadowCascadeCount; ++cascade) {
                    if ((redrawCascades & (1u << cascade)) && Render::cascadeNeedsCaster(cascadeViewProj[cascade], resident.box))
                        bits |= 1u << static_cast<unsigned>(cascadeList(cascade));
                }
            }
        }
        membership[i] = bits;
        for (std::size_t list = 0; list < kListCount; ++list)
            if (bits & (1u << list))
                entries += commandsInList(list, i);
    }

    reserve(frame, entries);

    const std::uint32_t pageSlots = static_cast<std::uint32_t>(arena.pageSlots());
    const auto bucket = [pageSlots](std::size_t list, std::uint32_t page) { return list * pageSlots + page; };
    std::vector<std::uint32_t>& counts = countScratch;
    counts.assign(kListCount * pageSlots, 0);
    for (std::size_t i = 0; i < residents.size(); ++i)
        for (std::size_t list = 0; list < kListCount; ++list)
            if (membership[i] & (1u << list))
                counts[bucket(list, residents[i].mesh->block.page)] += static_cast<std::uint32_t>(commandsInList(list, i));

    commandScratch.resize(entries);
    instanceScratch.resize(entries);
    std::vector<std::uint32_t>& next = nextScratch;
    next.assign(counts.size(), 0);
    geometry.visibleDraws = geometry.waterDraws = geometry.shadowDraws = 0;
    std::uint32_t running = 0;
    for (std::size_t list = 0; list < kListCount; ++list) {
        std::vector<Run>& runs = frame.runs[list];
        runs.clear();
        std::size_t drawn = 0;
        for (std::uint32_t page = 0; page < pageSlots; ++page) {
            const std::uint32_t count = counts[bucket(list, page)];
            next[bucket(list, page)] = list == static_cast<std::size_t>(DrawList::Water) ? running + count : running;
            if (count > 0 && arena.hasPage(page)) {
                runs.push_back({ page, running, count });
                drawn += count;
            }
            running += count;
        }
        if (list == static_cast<std::size_t>(DrawList::Visible))
            geometry.visibleDraws = drawn;
        else if (list == static_cast<std::size_t>(DrawList::Water))
            geometry.waterDraws = drawn;
        else
            geometry.shadowDraws += drawn;
    }

    const std::size_t waterList = static_cast<std::size_t>(DrawList::Water);
    for (std::size_t i = 0; i < residents.size(); ++i) {
        const Resident& resident = residents[i];
        const ChunkMesh& mesh = *resident.mesh;
        for (std::size_t list = 0; list < kListCount; ++list) {
            if (!(membership[i] & (1u << list)))
                continue;
            std::uint32_t& position = next[bucket(list, mesh.block.page)];
            const auto emit = [&](std::uint32_t firstIndex, std::uint32_t indexCount, bool fromEnd) {
                const std::uint32_t slotIndex = fromEnd ? --position : position++;
                commandScratch[slotIndex] = { .indexCount = indexCount,
                                              .instanceCount = 1,
                                              .firstIndex = firstIndex,
                                              .vertexOffset = static_cast<std::int32_t>(mesh.firstVertex),
                                              .firstInstance = slotIndex };
                instanceScratch[slotIndex] = resident.offset;
            };
            if (list == waterList) {
                emit(mesh.firstWaterIndex, mesh.waterIndexCount, true);
                continue;
            }
            const std::uint8_t groups = list == static_cast<std::size_t>(DrawList::Visible) ? resident.cameraGroups : shadowGroups;
            const std::size_t count = Render::solidRanges(mesh.firstIndex, mesh.groupStart, groups, ranges);
            for (std::size_t r = 0; r < count; ++r)
                emit(ranges[r].first, ranges[r].count, false);
        }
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
    float nearest = -1.0f;
    for (const Render::Aabb& box : residentBounds) {
        const float distance = glm::distance(position, glm::clamp(position, box.min, box.max));
        if (nearest < 0.0f || distance < nearest)
            nearest = distance;
    }
    return nearest;
}
}

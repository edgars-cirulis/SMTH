#include "Renderer.hpp"

#include "VulkanHelpers.hpp"
#include "engine/core/Log.hpp"
#include "engine/render/Frustum.hpp"
#include "engine/render/GtaoPolicy.hpp"
#include "engine/render/ShadowCascadePolicy.hpp"
#include "engine/render/ShadowProjection.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <iomanip>
#include <limits>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_set>
#include <utility>
#include <vector>

#include <glm/gtc/matrix_inverse.hpp>
#include <glm/gtc/matrix_transform.hpp>

namespace {
constexpr uint32_t kMaxTransforms = 4096;

constexpr uint32_t kVoxelAtlasTileSize = 16;
constexpr uint32_t kVoxelAtlasGrid = 4;
constexpr uint32_t kVoxelAtlasSize = kVoxelAtlasTileSize * kVoxelAtlasGrid;
// The current streamed world only keeps a few dozen world units around the
// player. Spending cascades across the camera's 2,000-unit visibility range
// destroys near-field shadow texel density, so keep the shadow distance sized
// for the active voxel world. This can become a world/render-distance setting
// when long-range terrain streaming is introduced.
constexpr float kVoxelShadowDistance = 128.0f;
constexpr float kCascadeBlendFraction = Engine::Render::kShadowCascadeBlendFraction;
// Quantize light-space caster depth bounds so streaming changes do not cause
// continuous shadow-depth rescaling. Relevant off-screen casters are included
// when their projected light-space XY bounds overlap a cascade's receiver area.
constexpr float kCascadeDepthPadding = 32.0f;
constexpr float kCascadeDepthRangeQuantum = 64.0f;

bool isSrgbSwapchainFormat(VkFormat format)
{
    return format == VK_FORMAT_B8G8R8A8_SRGB || format == VK_FORMAT_R8G8B8A8_SRGB;
}

std::vector<uint8_t> makeVoxelAtlasPixels()
{
    std::vector<uint8_t> pixels(kVoxelAtlasSize * kVoxelAtlasSize * 4u, 255u);
    const auto hash = [](uint32_t x, uint32_t y, uint32_t tile) {
        uint32_t h = 0x9e3779b9u ^ (x * 0x85ebca6bu) ^ (y * 0xc2b2ae35u) ^ (tile * 0x27d4eb2fu);
        h ^= h >> 16;
        h *= 0x7feb352du;
        h ^= h >> 15;
        h *= 0x846ca68bu;
        h ^= h >> 16;
        return h;
    };

    for (uint32_t tile = 0; tile < 16; ++tile) {
        for (uint32_t y = 0; y < kVoxelAtlasTileSize; ++y) {
            for (uint32_t x = 0; x < kVoxelAtlasTileSize; ++x) {
                const uint32_t h = hash(x, y, tile);
                int value = 226 + int(h % 27u) - 13;
                const bool speckle = (h & 0x0fu) == 0u;

                switch (tile) {
                    case 0:  // grass top: soft blades / mottling
                        value += ((x + 2u * y + (h >> 8u)) % 7u == 0u) ? -17 : 0;
                        break;
                    case 1:  // grass side: a distinct grassy lip over soil
                        if (y < 3u)
                            value = 238 + int(h % 15u);
                        else if (y == 3u)
                            value = 194 + int(h % 18u);
                        else
                            value -= int((y - 3u) / 3u) + 5;
                        if (speckle && y > 4u)
                            value -= 18;
                        break;
                    case 2:  // dirt
                        if (speckle)
                            value -= 35;
                        if (((x * 3u + y * 5u) % 13u) == 0u)
                            value -= 10;
                        break;
                    case 3:  // stone
                        if (speckle)
                            value -= 42;
                        if (((x + y * 2u) % 11u) == 0u)
                            value -= 12;
                        break;
                    case 4:  // sand
                        if (speckle)
                            value -= 20;
                        break;
                    case 5:  // bark: vertical grooves
                        value -= int((x % 5u) == 0u ? 28u : ((x % 5u) == 1u ? 10u : 0u));
                        if (speckle)
                            value += 8;
                        break;
                    case 6: {  // wood end: restrained growth rings
                        const int dx = int(x) - 7;
                        const int dy = int(y) - 7;
                        const int radius = int(std::sqrt(float(dx * dx + dy * dy)));
                        if ((radius % 3) == 0)
                            value -= 24;
                        if (radius > 6)
                            value -= 12;
                        break;
                    }
                    case 7:  // broadleaf foliage
                        value -= int((h >> 9u) % 19u);
                        if (speckle)
                            value -= 22;
                        break;
                    case 8:  // brick with mortar seams
                        if ((y % 8u) == 0u || ((x + ((y / 8u) % 2u) * 4u) % 8u) == 0u)
                            value -= 42;
                        break;
                    case 9:  // moss
                        value -= int((h >> 10u) % 25u);
                        break;
                    case 10:  // water: soft horizontal ripple bands
                        value += ((y + (h & 3u)) % 6u == 0u) ? 8 : -3;
                        break;
                    case 11:  // snow
                        value = 242 + int(h % 12u);
                        if (speckle)
                            value -= 12;
                        break;
                    case 12:  // clay
                        value -= int((h >> 12u) % 18u);
                        if ((y % 6u) == 0u)
                            value -= 5;
                        break;
                    case 13:  // autumn foliage
                        value -= int((h >> 11u) % 22u);
                        break;
                    case 14:  // pine foliage
                        value -= int((h >> 10u) % 24u);
                        if ((x + y) % 7u == 0u)
                            value -= 9;
                        break;
                    case 15:  // dark dungeon stone
                        value -= 32;
                        if (speckle)
                            value -= 30;
                        break;
                }

                const uint32_t px = (tile % kVoxelAtlasGrid) * kVoxelAtlasTileSize + x;
                const uint32_t py = (tile / kVoxelAtlasGrid) * kVoxelAtlasTileSize + y;
                const std::size_t offset = (std::size_t(py) * kVoxelAtlasSize + px) * 4u;
                const uint8_t c = static_cast<uint8_t>(std::clamp(value, 150, 255));
                pixels[offset + 0] = c;
                pixels[offset + 1] = c;
                pixels[offset + 2] = c;
                // Deterministic clustered cutouts give broadleaf, autumn and
                // pine foliage a lighter, porous silhouette. The same atlas
                // is sampled by colour, depth-prepass and shadow pipelines.
                const bool foliageTile = (tile == 7u || tile == 13u || tile == 14u);
                const uint32_t holeBits = (h >> 17u) & 0x0fu;
                const uint32_t holeThreshold = tile == 14u ? 4u : 3u;
                pixels[offset + 3] = (foliageTile && holeBits < holeThreshold) ? 0u : 255u;
            }
        }
    }
    return pixels;
}

struct alignas(16) GtaoPushConstants {
    glm::mat4 invProjection{ 1.0f };
    glm::vec2 fullResolution{ 1.0f };
    glm::vec2 aoResolution{ 1.0f };
    float sampleRadiusPixels = Engine::Render::kGtaoSampleRadiusPixels;
    float radiusWorld = Engine::Render::kGtaoRadiusWorld;
    float bias = Engine::Render::kGtaoBias;
    float intensity = Engine::Render::kGtaoIntensity;
    float minimumVisibility = Engine::Render::kGtaoMinimumRawVisibility;
    float nearSampleExponent = Engine::Render::kGtaoNearSampleExponent;
    float contactGain = Engine::Render::kGtaoContactGain;
    float padding = 0.0f;
    int directionCount = Engine::Render::kGtaoDirectionCount;
    int stepCount = Engine::Render::kGtaoStepCount;
    int padding2 = 0;
    int padding3 = 0;
};

struct alignas(16) GtaoBlurPushConstants {
    glm::mat4 invProjection{ 1.0f };
    glm::ivec2 direction{ 1, 0 };
    glm::ivec2 aoSize{ 1, 1 };
    glm::vec2 fullResolution{ 1.0f };
    float depthSigma = Engine::Render::kGtaoDepthSigma;
    float nearPlane = 0.1f;
    float farPlane = 2000.0f;
    float pad = 0.0f;
};

struct alignas(16) GtaoUpsamplePushConstants {
    glm::mat4 invProjection{ 1.0f };
    glm::ivec2 fullSize{ 1, 1 };
    glm::ivec2 halfSize{ 1, 1 };
    float depthSigma = Engine::Render::kGtaoDepthSigma;
    float nearPlane = 0.1f;
    float farPlane = 2000.0f;
    float pad = 0.0f;
};
static_assert(sizeof(GtaoPushConstants) == 128);
static_assert(offsetof(GtaoPushConstants, sampleRadiusPixels) == 80);
static_assert(offsetof(GtaoPushConstants, minimumVisibility) == 96);
static_assert(offsetof(GtaoPushConstants, directionCount) == 112);
static_assert(sizeof(GtaoBlurPushConstants) == 112);
static_assert(sizeof(GtaoUpsamplePushConstants) == 96);

static VkPipelineShaderStageCreateInfo shaderStage(VkShaderStageFlagBits stage, VkShaderModule mod, const char* entry = "main")
{
    VkPipelineShaderStageCreateInfo s{ VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO };
    s.stage = stage;
    s.module = mod;
    s.pName = entry;
    return s;
}

static void writeMat4(float out16[16], const glm::mat4& m)
{
    std::memcpy(out16, &m[0][0], sizeof(float) * 16);
}

static void transitionImage(VkCommandBuffer cmd, VkImage img, VkImageAspectFlags aspect, VkImageLayout oldLayout, VkImageLayout newLayout)
{
    VkImageMemoryBarrier b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER };
    b.oldLayout = oldLayout;
    b.newLayout = newLayout;
    b.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange.aspectMask = aspect;
    b.subresourceRange.baseMipLevel = 0;
    b.subresourceRange.levelCount = 1;
    b.subresourceRange.baseArrayLayer = 0;
    b.subresourceRange.layerCount = 1;

    VkPipelineStageFlags srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
    VkPipelineStageFlags dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;

    if (oldLayout == VK_IMAGE_LAYOUT_UNDEFINED && newLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL) {
        b.srcAccessMask = 0;
        b.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        srcStage = VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT;
        dstStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
    } else if (oldLayout == VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL && newLayout == VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL) {
        b.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
        b.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
        srcStage = VK_PIPELINE_STAGE_TRANSFER_BIT;
        dstStage = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    } else {
        b.srcAccessMask = 0;
        b.dstAccessMask = 0;
        srcStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
        dstStage = VK_PIPELINE_STAGE_ALL_COMMANDS_BIT;
    }

    vkCmdPipelineBarrier(cmd, srcStage, dstStage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

static void createTexture2D(VulkanContext& vk,
                            UploadManager& up,
                            Renderer::Texture& tex,
                            uint32_t w,
                            uint32_t h,
                            VkFormat fmt,
                            const uint8_t* rgbaPixels)
{
    VkDevice dev = vk.device();
    VkPhysicalDevice phys = vk.physicalDevice();

    tex.width = w;
    tex.height = h;
    tex.format = fmt;

    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = fmt;
    ici.extent = VkExtent3D{ w, h, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    vkCheck(vkCreateImage(dev, &ici, nullptr, &tex.image), "vkCreateImage(tex)");
    VkMemoryRequirements mr{};
    vkGetImageMemoryRequirements(dev, tex.image, &mr);

    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mai.allocationSize = mr.size;
    mai.memoryTypeIndex = findMemoryType(phys, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkCheck(vkAllocateMemory(dev, &mai, nullptr, &tex.mem), "vkAllocateMemory(tex)");
    vkCheck(vkBindImageMemory(dev, tex.image, tex.mem, 0), "vkBindImageMemory(tex)");

    const VkDeviceSize byteSize = (VkDeviceSize)w * (VkDeviceSize)h * 4ull;
    const auto allocation = up.alloc(byteSize, 4);
    if (!allocation.cpu)
        throw std::runtime_error("Texture upload exceeds the available staging-buffer capacity");
    std::memcpy(allocation.cpu, rgbaPixels, static_cast<std::size_t>(byteSize));

    transitionImage(up.cmd(), tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL);

    VkBufferImageCopy bic{};
    bic.bufferOffset = allocation.srcOffset;
    bic.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    bic.imageSubresource.mipLevel = 0;
    bic.imageSubresource.baseArrayLayer = 0;
    bic.imageSubresource.layerCount = 1;
    bic.imageExtent = VkExtent3D{ w, h, 1 };

    vkCmdCopyBufferToImage(up.cmd(), up.stagingBuffer(), tex.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &bic);

    up.markRecorded();

    transitionImage(up.cmd(), tex.image, VK_IMAGE_ASPECT_COLOR_BIT, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                    VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL);

    VkImageViewCreateInfo vci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
    vci.image = tex.image;
    vci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vci.format = fmt;
    vci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    vci.subresourceRange.levelCount = 1;
    vci.subresourceRange.layerCount = 1;
    vkCheck(vkCreateImageView(dev, &vci, nullptr, &tex.view), "vkCreateImageView(tex)");

    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.maxLod = 0.0f;
    sci.maxAnisotropy = 1.0f;
    sci.anisotropyEnable = VK_FALSE;
    vkCheck(vkCreateSampler(dev, &sci, nullptr, &tex.sampler), "vkCreateSampler(tex)");
}

static void
createSolidTexture(VulkanContext& vk, UploadManager& up, Renderer::Texture& tex, VkFormat fmt, uint8_t r, uint8_t g, uint8_t b, uint8_t a)
{
    uint8_t px[4]{ r, g, b, a };
    createTexture2D(vk, up, tex, 1, 1, fmt, px);
}

}  // namespace

VkShaderModule Renderer::makeShader(VulkanContext& vk, const char* path)
{
    const auto bytes = readFile(path);
    if (bytes.empty() || bytes.size() % sizeof(std::uint32_t) != 0)
        throw std::runtime_error(std::string("Invalid SPIR-V bytecode size: ") + path);

    VkShaderModuleCreateInfo ci{ VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO };
    ci.codeSize = bytes.size();
    ci.pCode = reinterpret_cast<const std::uint32_t*>(bytes.data());
    VkShaderModule mod{};
    vkCheck(vkCreateShaderModule(vk.device(), &ci, nullptr, &mod), "vkCreateShaderModule");
    return mod;
}

void Renderer::init(VulkanContext& vk)
{
    startTimeSeconds = glfwGetTime();
    VkPhysicalDeviceProperties deviceProperties{};
    vkGetPhysicalDeviceProperties(vk.physicalDevice(), &deviceProperties);
    gpuDeviceName = deviceProperties.deviceName;
    createDebugOverlayBuffers(vk);
    // Independent chunk meshes are currently frustum-culled on the CPU. The old
    // single-mesh indirect culler was not valid for distinct vertex/index buffers;
    // a chunk-aware batched indirect path will be added after the chunk renderer.
    CFGC_LOGF("Voxel chunk renderer: independent GPU meshes with CPU frustum culling");

    upload.init(vk);
    createVoxelWorld(vk);
    createShadowResources(vk);
    createFrameResources(vk);
    createMaterialResources(vk);
    createGtaoResources(vk);
    createPipelines(vk);
}

void Renderer::shutdown(VulkanContext& vk)
{
    vkDeviceWaitIdle(vk.device());
    destroyPipelines(vk);
    destroyDebugOverlayBuffers(vk);
    destroyGtaoResources(vk);
    destroyVoxelWorld(vk);
    destroyShadowResources(vk);
    destroyMaterialResources(vk);
    destroyFrameResources(vk);
    upload.shutdown(vk);
}

void Renderer::createDebugOverlayBuffers(VulkanContext& vk)
{
    const VkDevice dev = vk.device();
    const VkPhysicalDevice phys = vk.physicalDevice();
    const VkDeviceSize bufferSize = sizeof(Engine::Render::Debug::Vertex) * kDebugOverlayVertexCapacity;

    for (DebugOverlayFrameBuffer& frame : debugOverlayFrames) {
        if (frame.buffer)
            continue;
        createBuffer(dev, phys, bufferSize, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, frame.buffer, frame.memory,
                     "vkCreateBuffer(debug overlay)");
        frame.mapped = mapMemory(dev, frame.memory, bufferSize);
    }
}

void Renderer::destroyDebugOverlayBuffers(VulkanContext& vk)
{
    const VkDevice dev = vk.device();
    for (DebugOverlayFrameBuffer& frame : debugOverlayFrames) {
        if (frame.mapped && frame.memory)
            vkUnmapMemory(dev, frame.memory);
        if (frame.buffer)
            vkDestroyBuffer(dev, frame.buffer, nullptr);
        if (frame.memory)
            vkFreeMemory(dev, frame.memory, nullptr);
        frame = {};
    }
}

void Renderer::createVoxelWorld(VulkanContext& vk)
{
    using namespace Engine::Voxel;

    const StarterWorldStats worldStats = chunkManager.initializeStarterWorld();
    // The starter world is created around the origin. The first update can shift
    // the active radius toward the actual camera without losing cached chunks.
    chunkManager.updateStreaming({ 0, 0, 0 }, 2, 0);
    chunkManager.scheduleDirtyMeshes(512);
    chunkManager.waitForMeshingIdle();
    const std::vector<ChunkMeshBuildResult> initialResults = chunkManager.takeCompletedMeshResults();

    upload.beginFrame(vk);
    voxelChunks.clear();
    voxelTriangleCount = 0;
    std::size_t uploadedVertices = 0;
    std::size_t uploadedIndices = 0;
    for (const ChunkMeshBuildResult& result : initialResults) {
        if (!result.buildSucceeded)
            throw std::runtime_error("Initial voxel chunk meshing failed");
        if (!result.mesh.empty()) {
            uploadedVertices += result.mesh.vertices.size();
            uploadedIndices += result.mesh.indices.size();
        }
        if (!uploadVoxelChunkMesh(vk, result)) {
            upload.endFrame(vk);
            throw std::runtime_error("Failed to upload initial voxel chunk mesh at (" + std::to_string(result.coordinate.x) + ", " +
                                     std::to_string(result.coordinate.y) + ", " + std::to_string(result.coordinate.z) + ")");
        }
    }

    if (voxelChunks.empty() || uploadedIndices == 0) {
        upload.endFrame(vk);
        throw std::runtime_error("Voxel starter world generated no visible chunk geometry");
    }

    // Voxel material is shared across chunks; geometry buffers remain independent.
    gpuMaterials.clear();
    gpuMaterials.resize(1);
    auto& material = gpuMaterials.front();
    const std::vector<uint8_t> voxelAtlas = makeVoxelAtlasPixels();
    createTexture2D(vk, upload, material.baseColor, kVoxelAtlasSize, kVoxelAtlasSize, VK_FORMAT_R8G8B8A8_SRGB, voxelAtlas.data());
    createSolidTexture(vk, upload, material.normal, VK_FORMAT_R8G8B8A8_UNORM, 128, 128, 255, 255);
    createSolidTexture(vk, upload, material.metalRough, VK_FORMAT_R8G8B8A8_UNORM, 0, 255, 0, 255);
    createSolidTexture(vk, upload, material.occlusion, VK_FORMAT_R8G8B8A8_UNORM, 255, 255, 255, 255);
    createSolidTexture(vk, upload, material.emissive, VK_FORMAT_R8G8B8A8_SRGB, 0, 0, 0, 255);
    createSolidTexture(vk, upload, whiteAoTexture, VK_FORMAT_R8G8B8A8_UNORM, 255, 255, 255, 255);

    upload.endFrame(vk);
    vkQueueWaitIdle(vk.graphicsQueue());

    CFGC_LOGF(
        "Voxel world ready: %zu source chunks, %zu uploaded GPU chunk meshes, %zu blocks; overworld wrote %zu blocks and %zu trees; "
        "crypt placed %zu blocks at Y=%d; independent chunk meshes: %zu vertices, %zu triangles; async workers=%zu",
        worldStats.chunks, voxelChunks.size(), worldStats.blocks, worldStats.overworld.blocksWritten, worldStats.overworld.treesCreated,
        worldStats.crypt.blocksPlaced, worldStats.cryptFloorY, uploadedVertices, voxelTriangleCount, chunkManager.workerCount());
}

bool Renderer::uploadVoxelChunkMesh(VulkanContext& vk, const Engine::Voxel::ChunkMeshBuildResult& result)
{
    using namespace Engine::Voxel;
    if (!result.buildSucceeded || !chunkManager.isResultCurrent(result))
        return false;

    auto old = voxelChunks.find(result.coordinate);
    if (old != voxelChunks.end() && old->second->revisionToken == result.revisionToken)
        return chunkManager.markMeshUploaded(result);
    if (result.mesh.empty()) {
        if (!chunkManager.markMeshUploaded(result))
            return false;
        if (old != voxelChunks.end()) {
            voxelTriangleCount -= std::min(voxelTriangleCount, old->second->triangleCount);
            old->second->mesh.destroy(vk);
            voxelChunks.erase(old);
        }
        return true;
    }

    if (result.mesh.vertices.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()) ||
        result.mesh.indices.size() > static_cast<std::size_t>(std::numeric_limits<std::uint32_t>::max()))
        throw std::runtime_error("Voxel chunk exceeds 32-bit mesh indexing capacity");

    std::vector<Vertex> vertices;
    vertices.reserve(result.mesh.vertices.size());
    for (const VoxelVertex& source : result.mesh.vertices) {
        Vertex vertex{};
        vertex.pos = { source.position.x, source.position.y, source.position.z };
        vertex.nrm = { source.normal.x, source.normal.y, source.normal.z };
        vertex.uv = { source.uv.x, source.uv.y };
        vertex.color = { source.color.x, source.color.y, source.color.z, source.color.w };
        vertex.textureTile = source.textureTile;
        vertex.voxelAo = source.ambientOcclusion;

        const glm::vec3 normal = glm::normalize(vertex.nrm);
        const glm::vec3 helper = std::abs(normal.y) < 0.9f ? glm::vec3(0, 1, 0) : glm::vec3(1, 0, 0);
        const glm::vec3 tangent = glm::normalize(glm::cross(helper, normal));
        vertex.tangent = glm::vec4(tangent, 1.0f);
        vertices.push_back(vertex);
    }

    auto replacement = std::make_unique<GpuVoxelChunk>();
    replacement->coordinate = result.coordinate;
    replacement->triangleCount = result.mesh.triangleCount();
    replacement->vertexCount = vertices.size();
    replacement->indexCount = result.mesh.indices.size();
    replacement->revisionToken = result.revisionToken;
    if (!replacement->mesh.create(vk, upload, vertices, result.mesh.indices))
        return false;
    replacement->boundsMin = replacement->mesh.boundsMin();
    replacement->boundsMax = replacement->mesh.boundsMax();

    // The world may have changed while the worker was meshing. Do not publish a
    // stale upload; retire it safely and let the current dirty revision rebuild.
    if (!chunkManager.markMeshUploaded(result)) {
        replacement->mesh.destroy(vk);
        return false;
    }

    if (old != voxelChunks.end()) {
        voxelTriangleCount -= std::min(voxelTriangleCount, old->second->triangleCount);
        old->second->mesh.destroy(vk);
        old->second = std::move(replacement);
    } else {
        voxelChunks.emplace(result.coordinate, std::move(replacement));
    }
    voxelTriangleCount += result.mesh.triangleCount();
    return true;
}

void Renderer::updateVoxelChunks(VulkanContext& vk, const glm::vec3& cameraPosition)
{
    using namespace Engine::Voxel;
    const Int3 center{ floorDiv(static_cast<int>(std::floor(cameraPosition.x)), ChunkSize), 0,
                       floorDiv(static_cast<int>(std::floor(cameraPosition.z)), ChunkSize) };
    chunkManager.updateStreaming(center, 2, 8);

    std::vector<ChunkMeshBuildResult> results = chunkManager.takeCompletedMeshResults();
    bool uploadStarted = false;
    for (const ChunkMeshBuildResult& result : results) {
        if (!result.buildSucceeded || !chunkManager.isResultCurrent(result))
            continue;
        if (!result.mesh.empty() && !uploadStarted) {
            upload.beginFrame(vk);
            uploadStarted = true;
        }
        if (!uploadVoxelChunkMesh(vk, result))
            CFGC_LOGF("Voxel chunk mesh update deferred at (%d, %d, %d); source revision changed or upload failed", result.coordinate.x,
                      result.coordinate.y, result.coordinate.z);
    }
    if (uploadStarted)
        upload.endFrame(vk);

    // Remove GPU buffers for chunks evicted from the active world. Mesh::destroy
    // defers VkBuffer/VkDeviceMemory destruction until the current frame fence is
    // complete, so prior command buffers cannot observe freed resources.
    const std::vector<Int3> loaded = chunkManager.loadedChunkCoordinates();
    std::unordered_set<Int3, Int3Hash> active;
    active.reserve(loaded.size());
    for (const Int3 coord : loaded)
        active.insert(coord);
    for (auto it = voxelChunks.begin(); it != voxelChunks.end();) {
        if (active.find(it->first) != active.end()) {
            ++it;
            continue;
        }
        voxelTriangleCount -= std::min(voxelTriangleCount, it->second->triangleCount);
        it->second->mesh.destroy(vk);
        it = voxelChunks.erase(it);
    }

    chunkManager.scheduleDirtyMeshes(8);
}

void Renderer::destroyVoxelWorld(VulkanContext& vk)
{
    chunkManager.shutdown();
    for (auto& [coord, chunk] : voxelChunks) {
        (void)coord;
        if (chunk)
            chunk->mesh.destroy(vk);
    }
    voxelChunks.clear();
    voxelTriangleCount = 0;

    for (auto& material : gpuMaterials) {
        material.baseColor.destroy(vk);
        material.normal.destroy(vk);
        material.metalRough.destroy(vk);
        material.occlusion.destroy(vk);
        material.emissive.destroy(vk);
    }
    whiteAoTexture.destroy(vk);
    gpuMaterials.clear();
}

void Renderer::makeCascadeViewProjections(const RenderScene& scene,
                                          glm::mat4 outMatrices[4],
                                          glm::vec4& outSplits,
                                          glm::vec4& outDepthRanges) const
{
    // Practical Split Scheme (PSSM): blend logarithmic and uniform partitions.
    // All four maps share one light-space depth transform. This is important
    // for seamless transitions: a receiver has the same normalized depth and
    // depth-bias scale regardless of which cascade is sampling it.
    constexpr float kSplitLambda = 0.65f;
    constexpr float kMinShadowRadius = 8.0f;
    const float cameraNear = std::max(scene.camera.nearPlane, 0.01f);
    const float cameraFar = std::max(cameraNear + 1.0f, std::min(scene.camera.farPlane, kVoxelShadowDistance));
    const glm::vec3 lightDirection =
        glm::normalize((glm::length(scene.sun.direction) > 1.0e-4f) ? scene.sun.direction : glm::vec3(-0.4f, -1.0f, -0.3f));

    const glm::vec3 forward = glm::normalize(scene.camera.forward);
    const glm::vec3 right = glm::normalize(scene.camera.right);
    const glm::vec3 up = glm::normalize(scene.camera.up);
    const float tanHalfFov = std::tan(std::clamp(scene.camera.fovRadians, 0.1f, 3.0f) * 0.5f);
    const float aspect = std::max(scene.camera.aspect, 0.1f);

    // Translation-free light basis. It is shared by receiver fitting,
    // caster fitting and the final light view, so all bounds use one frame.
    const glm::vec3 lightUp = std::abs(glm::dot(lightDirection, glm::vec3(0, 1, 0))) > 0.95f ? glm::vec3(0, 0, 1) : glm::vec3(0, 1, 0);
    const glm::mat4 lightOrientation = glm::lookAt(glm::vec3(0.0f), -lightDirection, lightUp);

    struct CascadeFit {
        float minX = 0.0f;
        float maxX = 0.0f;
        float minY = 0.0f;
        float maxY = 0.0f;
    };
    std::array<CascadeFit, kShadowCascadeCount> fits{};

    float globalMinDepth = std::numeric_limits<float>::max();
    float globalMaxDepth = std::numeric_limits<float>::lowest();
    float previousSplit = cameraNear;

    // Fit receiver XY independently for each cascade, but accumulate receiver
    // depth into one shared range. The next cascade's near slice begins at the
    // exact point where the previous cascade starts its transition blend.
    for (uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        const float p = float(cascade + 1) / float(kShadowCascadeCount);
        const float logarithmic = cameraNear * std::pow(cameraFar / cameraNear, p);
        const float uniform = cameraNear + (cameraFar - cameraNear) * p;
        const float split = kSplitLambda * logarithmic + (1.0f - kSplitLambda) * uniform;
        outSplits[cascade] = split;

        float sliceNear = previousSplit;
        if (cascade > 0) {
            const float previousIntervalStart = (cascade == 1) ? cameraNear : outSplits[cascade - 2];
            sliceNear = Engine::Render::cascadeBlendStart(previousIntervalStart, previousSplit, kCascadeBlendFraction);
        }

        glm::vec3 corners[8]{};
        uint32_t cornerIndex = 0;
        for (float distance : { sliceNear, split }) {
            const float halfHeight = tanHalfFov * distance;
            const float halfWidth = halfHeight * aspect;
            const glm::vec3 sliceCenter = scene.camera.position + forward * distance;
            corners[cornerIndex++] = sliceCenter - right * halfWidth - up * halfHeight;
            corners[cornerIndex++] = sliceCenter + right * halfWidth - up * halfHeight;
            corners[cornerIndex++] = sliceCenter - right * halfWidth + up * halfHeight;
            corners[cornerIndex++] = sliceCenter + right * halfWidth + up * halfHeight;
        }

        glm::vec3 center(0.0f);
        for (const glm::vec3& corner : corners)
            center += corner;
        center /= 8.0f;

        // The enclosing sphere keeps the XY extent rotation-invariant. Its
        // radius only changes in quantized world-space increments.
        float radius = 0.0f;
        for (const glm::vec3& corner : corners)
            radius = std::max(radius, glm::length(corner - center));
        radius = std::max(radius, kMinShadowRadius);
        radius = std::ceil(radius * 16.0f) / 16.0f;

        glm::vec3 receiverLightMin(std::numeric_limits<float>::max());
        glm::vec3 receiverLightMax(std::numeric_limits<float>::lowest());
        for (const glm::vec3& corner : corners) {
            const glm::vec3 q = glm::vec3(lightOrientation * glm::vec4(corner, 1.0f));
            receiverLightMin = glm::min(receiverLightMin, q);
            receiverLightMax = glm::max(receiverLightMax, q);
        }
        globalMinDepth = std::min(globalMinDepth, receiverLightMin.z);
        globalMaxDepth = std::max(globalMaxDepth, receiverLightMax.z);

        const float halfExtent = radius + 2.0f;
        const float texelWorld = (halfExtent * 2.0f) / float(kShadowResolution);
        const float centerX = std::round(((receiverLightMin.x + receiverLightMax.x) * 0.5f) / texelWorld) * texelWorld;
        const float centerY = std::round(((receiverLightMin.y + receiverLightMax.y) * 0.5f) / texelWorld) * texelWorld;
        fits[cascade] = {
            centerX - halfExtent,
            centerX + halfExtent,
            centerY - halfExtent,
            centerY + halfExtent,
        };
        previousSplit = split;
    }

    // A caster may be outside the camera frustum and still cast into any of
    // the four receiver footprints. Transform each resident chunk AABB once,
    // include it if it overlaps at least one cascade, then share the resulting
    // conservative depth interval between all maps.
    for (const auto& [chunkCoord, chunk] : voxelChunks) {
        (void)chunkCoord;
        if (!chunk || chunk->mesh.indexCount() == 0)
            continue;

        const glm::vec3& bmin = chunk->boundsMin;
        const glm::vec3& bmax = chunk->boundsMax;
        const glm::vec3 boundsCorners[8] = {
            { bmin.x, bmin.y, bmin.z }, { bmax.x, bmin.y, bmin.z }, { bmin.x, bmax.y, bmin.z }, { bmax.x, bmax.y, bmin.z },
            { bmin.x, bmin.y, bmax.z }, { bmax.x, bmin.y, bmax.z }, { bmin.x, bmax.y, bmax.z }, { bmax.x, bmax.y, bmax.z },
        };

        glm::vec3 lightMin(std::numeric_limits<float>::max());
        glm::vec3 lightMax(std::numeric_limits<float>::lowest());
        for (const glm::vec3& corner : boundsCorners) {
            const glm::vec3 q = glm::vec3(lightOrientation * glm::vec4(corner, 1.0f));
            lightMin = glm::min(lightMin, q);
            lightMax = glm::max(lightMax, q);
        }

        bool overlapsAnyCascade = false;
        for (const CascadeFit& fit : fits) {
            const bool overlaps = lightMax.x >= fit.minX && lightMin.x <= fit.maxX && lightMax.y >= fit.minY && lightMin.y <= fit.maxY;
            overlapsAnyCascade = overlapsAnyCascade || overlaps;
        }
        if (overlapsAnyCascade) {
            globalMinDepth = std::min(globalMinDepth, lightMin.z);
            globalMaxDepth = std::max(globalMaxDepth, lightMax.z);
        }
    }

    const Engine::Render::ShadowDepthRange depthRange =
        Engine::Render::quantizeShadowDepthRange(globalMinDepth, globalMaxDepth, kCascadeDepthPadding, kCascadeDepthRangeQuantum);
    constexpr float nearDistance = 0.1f;
    const float eyeDistance = depthRange.maximum + nearDistance;
    const float farDistance = std::max(nearDistance + 1.0f, eyeDistance - depthRange.minimum);
    const glm::vec3 lightEye = lightDirection * eyeDistance;
    const glm::mat4 lightView = glm::lookAt(lightEye, lightEye - lightDirection, lightUp);
    const float sharedDepthRange = farDistance - nearDistance;

    // Only the light-space XY projection varies between cascades. Shared Z
    // mapping makes depth precision and world-unit bias identical at seams.
    for (uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
        const CascadeFit& fit = fits[cascade];
        const Engine::Render::ShadowProjectionMatrix projection =
            Engine::Render::makeVulkanShadowOrthoRH_ZO(fit.minX, fit.maxX, fit.minY, fit.maxY, nearDistance, farDistance);

        glm::mat4 lightProj(1.0f);
        for (std::size_t column = 0; column < 4; ++column) {
            for (std::size_t row = 0; row < 4; ++row)
                lightProj[static_cast<int>(column)][static_cast<int>(row)] = projection[column * 4 + row];
        }

        outMatrices[cascade] = lightProj * lightView;
        outDepthRanges[cascade] = sharedDepthRange;
    }
}

void Renderer::createShadowResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    VkPhysicalDevice phys = vk.physicalDevice();
    VkImageCreateInfo ici{ VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO };
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = VK_FORMAT_D32_SFLOAT;
    ici.extent = { kShadowResolution, kShadowResolution, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = kShadowCascadeCount;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_DEPTH_STENCIL_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    vkCheck(vkCreateImage(dev, &ici, nullptr, &shadowImage), "vkCreateImage(shadow array)");
    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(dev, shadowImage, &req);
    VkMemoryAllocateInfo mai{ VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO };
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = findMemoryType(phys, req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    vkCheck(vkAllocateMemory(dev, &mai, nullptr, &shadowMemory), "vkAllocateMemory(shadow array)");
    vkCheck(vkBindImageMemory(dev, shadowImage, shadowMemory, 0), "vkBindImageMemory(shadow array)");

    for (uint32_t layer = 0; layer < kShadowCascadeCount; ++layer) {
        VkImageViewCreateInfo layerVci{ VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO };
        layerVci.image = shadowImage;
        layerVci.viewType = VK_IMAGE_VIEW_TYPE_2D;
        layerVci.format = VK_FORMAT_D32_SFLOAT;
        layerVci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_DEPTH_BIT;
        layerVci.subresourceRange.levelCount = 1;
        layerVci.subresourceRange.baseArrayLayer = layer;
        layerVci.subresourceRange.layerCount = 1;
        vkCheck(vkCreateImageView(dev, &layerVci, nullptr, &shadowLayerViews[layer]), "vkCreateImageView(shadow cascade layer)");
    }

    VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
    sci.magFilter = VK_FILTER_NEAREST;
    sci.minFilter = VK_FILTER_NEAREST;
    sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_BORDER;
    sci.borderColor = VK_BORDER_COLOR_FLOAT_OPAQUE_WHITE;
    sci.maxLod = 0.0f;
    vkCheck(vkCreateSampler(dev, &sci, nullptr, &shadowSampler), "vkCreateSampler(shadow)");
}

void Renderer::destroyShadowResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    if (shadowSampler)
        vkDestroySampler(dev, shadowSampler, nullptr);
    for (auto& view : shadowLayerViews) {
        if (view)
            vkDestroyImageView(dev, view, nullptr);
        view = {};
    }
    if (shadowImage)
        vkDestroyImage(dev, shadowImage, nullptr);
    if (shadowMemory)
        vkFreeMemory(dev, shadowMemory, nullptr);
    shadowSampler = {};
    shadowImage = {};
    shadowMemory = {};
    shadowImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
}

void Renderer::createFrameResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    VkPhysicalDevice phys = vk.physicalDevice();

    VkDescriptorSetLayoutBinding bs[5]{};

    bs[0].binding = ShaderLayout::BIND_CAMERA;
    bs[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bs[0].descriptorCount = 1;
    bs[0].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    bs[1].binding = ShaderLayout::BIND_LIGHT;
    bs[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bs[1].descriptorCount = 1;
    bs[1].stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;

    bs[2].binding = ShaderLayout::BIND_TRANSFORMS;
    bs[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    bs[2].descriptorCount = 1;
    bs[2].stageFlags = VK_SHADER_STAGE_VERTEX_BIT;

    bs[3].binding = ShaderLayout::BIND_SHADOW_MAP;
    bs[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bs[3].descriptorCount = kShadowCascadeCount;
    bs[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    bs[4].binding = ShaderLayout::BIND_GTAO;
    bs[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bs[4].descriptorCount = 1;
    bs[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    lci.bindingCount = 5;
    lci.pBindings = bs;
    vkCheck(vkCreateDescriptorSetLayout(dev, &lci, nullptr, &frameSetLayout), "vkCreateDescriptorSetLayout(frameSetLayout)");

    VkDescriptorPoolSize ps[3]{};
    ps[0].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    ps[0].descriptorCount = kFramesInFlight * 2;
    ps[1].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
    ps[1].descriptorCount = kFramesInFlight;
    ps[2].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    ps[2].descriptorCount = kFramesInFlight * (kShadowCascadeCount + 1);

    VkDescriptorPoolCreateInfo pci{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    pci.maxSets = kFramesInFlight;
    pci.poolSizeCount = 3;
    pci.pPoolSizes = ps;
    vkCheck(vkCreateDescriptorPool(dev, &pci, nullptr, &framePool), "vkCreateDescriptorPool(framePool)");

    VkDescriptorSetLayout layouts[kFramesInFlight]{};
    for (uint32_t i = 0; i < kFramesInFlight; ++i)
        layouts[i] = frameSetLayout;

    VkDescriptorSetAllocateInfo asi{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    asi.descriptorPool = framePool;
    asi.descriptorSetCount = kFramesInFlight;
    asi.pSetLayouts = layouts;

    VkDescriptorSet sets[kFramesInFlight]{};
    vkCheck(vkAllocateDescriptorSets(dev, &asi, sets), "vkAllocateDescriptorSets(frame sets)");

    constexpr VkDeviceSize CAMERA_SIZE = sizeof(ShaderLayout::CameraUBO);
    constexpr VkDeviceSize LIGHT_SIZE = sizeof(ShaderLayout::LightUBO);
    constexpr VkDeviceSize TRANSFORM_SSBO_SIZE = sizeof(glm::mat4) * 4096ull;

    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        frames[i].frameSet = sets[i];

        createBuffer(dev, phys, CAMERA_SIZE, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, frames[i].cameraUbo,
                     frames[i].cameraUboMem, "vkCreateBuffer(camera ubo)");
        frames[i].cameraUboMapped = mapMemory(dev, frames[i].cameraUboMem, CAMERA_SIZE);

        createBuffer(dev, phys, LIGHT_SIZE, VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, frames[i].lightUbo, frames[i].lightUboMem,
                     "vkCreateBuffer(light ubo)");
        frames[i].lightUboMapped = mapMemory(dev, frames[i].lightUboMem, LIGHT_SIZE);

        createBuffer(dev, phys, TRANSFORM_SSBO_SIZE, VK_BUFFER_USAGE_STORAGE_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, frames[i].transformSsbo,
                     frames[i].transformSsboMem, "vkCreateBuffer(transform ssbo)");
        frames[i].transformSsboMapped = mapMemory(dev, frames[i].transformSsboMem, TRANSFORM_SSBO_SIZE);

        VkDescriptorBufferInfo camBI{};
        camBI.buffer = frames[i].cameraUbo;
        camBI.offset = 0;
        camBI.range = CAMERA_SIZE;

        VkDescriptorBufferInfo lightBI{};
        lightBI.buffer = frames[i].lightUbo;
        lightBI.offset = 0;
        lightBI.range = LIGHT_SIZE;

        VkDescriptorBufferInfo tbi{};
        tbi.buffer = frames[i].transformSsbo;
        tbi.offset = 0;
        tbi.range = TRANSFORM_SSBO_SIZE;

        VkDescriptorImageInfo shadowInfos[kShadowCascadeCount]{};
        for (uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
            shadowInfos[cascade].sampler = shadowSampler;
            shadowInfos[cascade].imageView = shadowLayerViews[cascade];
            shadowInfos[cascade].imageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        }

        VkDescriptorImageInfo aoFallbackInfo{};
        aoFallbackInfo.sampler = whiteAoTexture.sampler;
        aoFallbackInfo.imageView = whiteAoTexture.view;
        aoFallbackInfo.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

        VkWriteDescriptorSet ws[5]{};

        ws[0].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[0].dstSet = frames[i].frameSet;
        ws[0].dstBinding = ShaderLayout::BIND_CAMERA;
        ws[0].descriptorCount = 1;
        ws[0].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        ws[0].pBufferInfo = &camBI;

        ws[1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[1].dstSet = frames[i].frameSet;
        ws[1].dstBinding = ShaderLayout::BIND_LIGHT;
        ws[1].descriptorCount = 1;
        ws[1].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        ws[1].pBufferInfo = &lightBI;

        ws[2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[2].dstSet = frames[i].frameSet;
        ws[2].dstBinding = ShaderLayout::BIND_TRANSFORMS;
        ws[2].descriptorCount = 1;
        ws[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
        ws[2].pBufferInfo = &tbi;

        ws[3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[3].dstSet = frames[i].frameSet;
        ws[3].dstBinding = ShaderLayout::BIND_SHADOW_MAP;
        ws[3].descriptorCount = kShadowCascadeCount;
        ws[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        ws[3].pImageInfo = shadowInfos;

        ws[4].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        ws[4].dstSet = frames[i].frameSet;
        ws[4].dstBinding = ShaderLayout::BIND_GTAO;
        ws[4].descriptorCount = 1;
        ws[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        ws[4].pImageInfo = &aoFallbackInfo;

        vkUpdateDescriptorSets(dev, 5, ws, 0, nullptr);
    }
}

void Renderer::destroyFrameResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        if (frames[i].cameraUboMapped) {
            vkUnmapMemory(dev, frames[i].cameraUboMem);
            frames[i].cameraUboMapped = nullptr;
        }
        if (frames[i].cameraUbo)
            vkDestroyBuffer(dev, frames[i].cameraUbo, nullptr);
        if (frames[i].cameraUboMem)
            vkFreeMemory(dev, frames[i].cameraUboMem, nullptr);

        if (frames[i].lightUboMapped) {
            vkUnmapMemory(dev, frames[i].lightUboMem);
            frames[i].lightUboMapped = nullptr;
        }
        if (frames[i].lightUbo)
            vkDestroyBuffer(dev, frames[i].lightUbo, nullptr);
        if (frames[i].lightUboMem)
            vkFreeMemory(dev, frames[i].lightUboMem, nullptr);

        if (frames[i].transformSsboMapped) {
            vkUnmapMemory(dev, frames[i].transformSsboMem);
            frames[i].transformSsboMapped = nullptr;
        }
        if (frames[i].transformSsbo)
            vkDestroyBuffer(dev, frames[i].transformSsbo, nullptr);
        if (frames[i].transformSsboMem)
            vkFreeMemory(dev, frames[i].transformSsboMem, nullptr);

        frames[i] = {};
    }
    if (framePool)
        vkDestroyDescriptorPool(dev, framePool, nullptr);
    if (frameSetLayout)
        vkDestroyDescriptorSetLayout(dev, frameSetLayout, nullptr);
    framePool = {};
    frameSetLayout = {};
}

void Renderer::createGtaoResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    gtaoEnabled = vk.gtaoStorageFormatSupported();
    if (!gtaoEnabled) {
        CFGC_LOGF("[GTAO WARN] GTAO disabled: no supported storage + sampled AO format; white AO fallback will be used");
        return;
    }

    auto makeSampler = [&](VkFilter filter, VkSampler& sampler, const char* label) {
        VkSamplerCreateInfo sci{ VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO };
        sci.magFilter = filter;
        sci.minFilter = filter;
        sci.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
        sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
        sci.minLod = 0.0f;
        sci.maxLod = 0.0f;
        sci.maxAnisotropy = 1.0f;
        sci.anisotropyEnable = VK_FALSE;
        vkCheck(vkCreateSampler(dev, &sci, nullptr, &sampler), label);
    };
    // Nearest sampling is intentional: depth and AO filtering use explicit
    // pixel taps, and this avoids requiring linear-filter support for R16_SFLOAT.
    makeSampler(VK_FILTER_NEAREST, gtaoDepthSampler, "vkCreateSampler(GTAO depth)");
    makeSampler(VK_FILTER_NEAREST, gtaoAoSampler, "vkCreateSampler(GTAO AO)");

    VkDescriptorSetLayoutBinding gtaoBindings[2]{};
    gtaoBindings[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    gtaoBindings[1] = { 1, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo gtaoLayoutInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    gtaoLayoutInfo.bindingCount = 2;
    gtaoLayoutInfo.pBindings = gtaoBindings;
    vkCheck(vkCreateDescriptorSetLayout(dev, &gtaoLayoutInfo, nullptr, &gtaoSetLayout), "vkCreateDescriptorSetLayout(GTAO)");

    VkDescriptorSetLayoutBinding filterBindings[3]{};
    filterBindings[0] = { 0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    filterBindings[1] = { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    filterBindings[2] = { 2, VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, 1, VK_SHADER_STAGE_COMPUTE_BIT, nullptr };
    VkDescriptorSetLayoutCreateInfo filterLayoutInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    filterLayoutInfo.bindingCount = 3;
    filterLayoutInfo.pBindings = filterBindings;
    vkCheck(vkCreateDescriptorSetLayout(dev, &filterLayoutInfo, nullptr, &gtaoFilterSetLayout), "vkCreateDescriptorSetLayout(GTAO filter)");

    // Per frame: one GTAO set (1 sampler + 1 storage image), two bilateral
    // blur sets and one upsample set (2 samplers + 1 storage each).
    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0] = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kFramesInFlight * 7 };
    poolSizes[1] = { VK_DESCRIPTOR_TYPE_STORAGE_IMAGE, kFramesInFlight * 4 };
    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.maxSets = kFramesInFlight * 4;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    vkCheck(vkCreateDescriptorPool(dev, &poolInfo, nullptr, &gtaoPool), "vkCreateDescriptorPool(GTAO)");

    VkDescriptorSetLayout layouts[kFramesInFlight * 4]{};
    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        layouts[i * 4 + 0] = gtaoSetLayout;
        layouts[i * 4 + 1] = gtaoFilterSetLayout;
        layouts[i * 4 + 2] = gtaoFilterSetLayout;
        layouts[i * 4 + 3] = gtaoFilterSetLayout;
    }
    VkDescriptorSet sets[kFramesInFlight * 4]{};
    VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocInfo.descriptorPool = gtaoPool;
    allocInfo.descriptorSetCount = kFramesInFlight * 4;
    allocInfo.pSetLayouts = layouts;
    vkCheck(vkAllocateDescriptorSets(dev, &allocInfo, sets), "vkAllocateDescriptorSets(GTAO)");

    for (uint32_t i = 0; i < kFramesInFlight; ++i) {
        frames[i].gtaoSet = sets[i * 4 + 0];
        frames[i].gtaoBlurHSet = sets[i * 4 + 1];
        frames[i].gtaoBlurVSet = sets[i * 4 + 2];
        frames[i].gtaoUpsampleSet = sets[i * 4 + 3];
    }
    CFGC_LOGF("[GTAO] Resources enabled (%s; half-resolution horizon + bilateral blur + full-resolution upsample)",
              vk.gtaoStorageFormat() == VK_FORMAT_R16_SFLOAT ? "R16_SFLOAT" : "R32_SFLOAT");
}

void Renderer::destroyGtaoResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    if (gtaoPool)
        vkDestroyDescriptorPool(dev, gtaoPool, nullptr);
    if (gtaoSetLayout)
        vkDestroyDescriptorSetLayout(dev, gtaoSetLayout, nullptr);
    if (gtaoFilterSetLayout)
        vkDestroyDescriptorSetLayout(dev, gtaoFilterSetLayout, nullptr);
    if (gtaoDepthSampler)
        vkDestroySampler(dev, gtaoDepthSampler, nullptr);
    if (gtaoAoSampler)
        vkDestroySampler(dev, gtaoAoSampler, nullptr);
    gtaoPool = {};
    gtaoSetLayout = {};
    gtaoFilterSetLayout = {};
    gtaoDepthSampler = {};
    gtaoAoSampler = {};
    gtaoEnabled = false;
    for (auto& frame : frames) {
        frame.gtaoSet = {};
        frame.gtaoBlurHSet = {};
        frame.gtaoBlurVSet = {};
        frame.gtaoUpsampleSet = {};
    }
}

void Renderer::createMaterialResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    const uint32_t count = static_cast<uint32_t>(std::max<size_t>(gpuMaterials.size(), 1));

    VkDescriptorSetLayoutBinding bindings[6]{};
    for (uint32_t i = 0; i < 3; ++i) {
        bindings[i].binding = i;
        bindings[i].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        bindings[i].descriptorCount = 1;
        bindings[i].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    }
    bindings[3].binding = ShaderLayout::BIND_OCCLUSION;
    bindings[3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[3].descriptorCount = 1;
    bindings[3].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[4].binding = ShaderLayout::BIND_EMISSIVE;
    bindings[4].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
    bindings[4].descriptorCount = 1;
    bindings[4].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
    bindings[5].binding = ShaderLayout::BIND_MATERIAL;
    bindings[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
    bindings[5].descriptorCount = 1;
    bindings[5].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;

    VkDescriptorSetLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO };
    layoutInfo.bindingCount = 6;
    layoutInfo.pBindings = bindings;
    vkCheck(vkCreateDescriptorSetLayout(dev, &layoutInfo, nullptr, &materialSetLayout), "vkCreateDescriptorSetLayout(material)");

    VkDescriptorPoolSize poolSizes[2]{};
    poolSizes[0] = { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, count * 5 };
    poolSizes[1] = { VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, count };
    VkDescriptorPoolCreateInfo poolInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO };
    poolInfo.maxSets = count;
    poolInfo.poolSizeCount = 2;
    poolInfo.pPoolSizes = poolSizes;
    vkCheck(vkCreateDescriptorPool(dev, &poolInfo, nullptr, &materialPool), "vkCreateDescriptorPool(material)");

    std::vector<VkDescriptorSetLayout> layouts(count, materialSetLayout);
    std::vector<VkDescriptorSet> sets(count);
    VkDescriptorSetAllocateInfo allocInfo{ VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO };
    allocInfo.descriptorPool = materialPool;
    allocInfo.descriptorSetCount = count;
    allocInfo.pSetLayouts = layouts.data();
    vkCheck(vkAllocateDescriptorSets(dev, &allocInfo, sets.data()), "vkAllocateDescriptorSets(materials)");

    for (uint32_t i = 0; i < count; ++i) {
        auto& material = gpuMaterials[i];
        material.descriptorSet = sets[i];
        createBuffer(dev, vk.physicalDevice(), sizeof(ShaderLayout::MaterialUBO), VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, material.ubo, material.uboMem,
                     "vkCreateBuffer(material UBO)");
        material.uboMapped = mapMemory(dev, material.uboMem, sizeof(ShaderLayout::MaterialUBO));
        ShaderLayout::MaterialUBO materialData{};
        std::memcpy(material.uboMapped, &materialData, sizeof(materialData));

        VkDescriptorImageInfo images[5]{};
        const Texture* textures[5] = { &material.baseColor, &material.normal, &material.metalRough, &material.occlusion,
                                       &material.emissive };
        for (uint32_t t = 0; t < 5; ++t) {
            images[t].sampler = textures[t]->sampler;
            images[t].imageView = textures[t]->view;
            images[t].imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
        }
        VkDescriptorBufferInfo bufferInfo{ material.ubo, 0, sizeof(ShaderLayout::MaterialUBO) };
        VkWriteDescriptorSet writes[6]{};
        for (uint32_t b = 0; b < 5; ++b) {
            writes[b].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
            writes[b].dstSet = material.descriptorSet;
            writes[b].dstBinding = b;
            writes[b].descriptorCount = 1;
            writes[b].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[b].pImageInfo = &images[b];
        }
        writes[5].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        writes[5].dstSet = material.descriptorSet;
        writes[5].dstBinding = ShaderLayout::BIND_MATERIAL;
        writes[5].descriptorCount = 1;
        writes[5].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
        writes[5].pBufferInfo = &bufferInfo;
        vkUpdateDescriptorSets(dev, 6, writes, 0, nullptr);
    }
}

void Renderer::destroyMaterialResources(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    for (auto& material : gpuMaterials) {
        if (material.uboMapped) {
            vkUnmapMemory(dev, material.uboMem);
            material.uboMapped = nullptr;
        }
        if (material.ubo)
            vkDestroyBuffer(dev, material.ubo, nullptr);
        if (material.uboMem)
            vkFreeMemory(dev, material.uboMem, nullptr);
        material.ubo = {};
        material.uboMem = {};
        material.descriptorSet = {};
    }
    if (materialPool)
        vkDestroyDescriptorPool(dev, materialPool, nullptr);
    if (materialSetLayout)
        vkDestroyDescriptorSetLayout(dev, materialSetLayout, nullptr);
    materialPool = {};
    materialSetLayout = {};
}

void Renderer::drawFrame(VulkanContext& vk, const RenderScene& scene)
{
    if (lastSwapchainGen != vk.swapchainGeneration()) {
        // The format policy is re-evaluated by VulkanContext during swapchain
        // recreation. Keep the optional pass disabled if the new extent cannot
        // be represented by the previously provisioned GTAO descriptor setup.
        gtaoEnabled = (gtaoPool != VK_NULL_HANDLE) && vk.gtaoStorageFormatSupported();
        destroyPipelines(vk);
        createPipelines(vk);
    }

    VkCommandBuffer cmd = graph.begin(vk);
    if (!cmd)
        return;

    const uint32_t fi = vk.currentFrameIndex();

    // Streaming, CPU mesh jobs and GPU buffer replacements are synchronized on
    // the render thread; workers never call Vulkan.
    updateVoxelChunks(vk, scene.camera.position);

    VkExtent2D ext = vk.swapchainExtent();
    float aspect = (ext.height > 0) ? ((float)ext.width / (float)ext.height) : 1.0f;

    VkViewport vp{};
    vp.x = 0.0f;
    vp.y = 0.0f;
    vp.width = (float)ext.width;
    vp.height = (float)ext.height;
    vp.minDepth = 0.0f;
    vp.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &vp);

    VkRect2D sc{};
    sc.offset = { 0, 0 };
    sc.extent = ext;
    vkCmdSetScissor(cmd, 0, 1, &sc);

    const FrustumPlanes cameraFrustum = makeFrustumPlanes(scene.camera.proj * scene.camera.view);
    const auto drawChunkMesh = [](VkCommandBuffer drawCmd, const GpuVoxelChunk& chunk) {
        const VkBuffer vertexBuffer = chunk.mesh.vertexBuffer();
        constexpr VkDeviceSize vertexOffset = 0;
        vkCmdBindVertexBuffers(drawCmd, 0, 1, &vertexBuffer, &vertexOffset);
        vkCmdBindIndexBuffer(drawCmd, chunk.mesh.indexBuffer(), 0, VK_INDEX_TYPE_UINT32);
        // Voxel positions are world-space; transform slot 0 is identity.
        vkCmdDrawIndexed(drawCmd, chunk.mesh.indexCount(), 1, 0, 0, 0);
    };

    const auto drawVisibleVoxelChunks = [&](VkCommandBuffer drawCmd, const FrustumPlanes& frustum) {
        for (const auto& [coord, chunkPtr] : voxelChunks) {
            if (!chunkPtr || chunkPtr->mesh.indexCount() == 0 || !chunkManager.isChunkRenderable(coord))
                continue;
            if (!frustumIntersectsAABB(frustum, chunkPtr->boundsMin, chunkPtr->boundsMax))
                continue;
            drawChunkMesh(drawCmd, *chunkPtr);
        }
    };

    const auto drawShadowCasterChunks = [&](VkCommandBuffer drawCmd) {
        // Include all resident meshes, including the streaming hysteresis ring.
        // The GPU clips them to the cascade; avoid a second CPU culling test
        // that could incorrectly reject an off-screen caster of a visible receiver.
        for (const auto& [coord, chunkPtr] : voxelChunks) {
            (void)coord;
            if (chunkPtr && chunkPtr->mesh.indexCount() > 0)
                drawChunkMesh(drawCmd, *chunkPtr);
        }
    };

    std::size_t visibleGpuChunks = 0;
    std::size_t visibleTriangles = 0;
    std::size_t visibleVertices = 0;
    std::size_t residentGpuChunks = 0;
    std::size_t residentVertices = 0;
    std::size_t residentGeometryBytes = 0;
    for (const auto& [coord, chunkPtr] : voxelChunks) {
        if (!chunkPtr || chunkPtr->mesh.indexCount() == 0)
            continue;
        ++residentGpuChunks;
        residentVertices += chunkPtr->vertexCount;
        residentGeometryBytes += chunkPtr->vertexCount * sizeof(Vertex) + chunkPtr->indexCount * sizeof(std::uint32_t);
        if (!chunkManager.isChunkRenderable(coord) || !frustumIntersectsAABB(cameraFrustum, chunkPtr->boundsMin, chunkPtr->boundsMax))
            continue;
        ++visibleGpuChunks;
        visibleTriangles += chunkPtr->triangleCount;
        visibleVertices += chunkPtr->vertexCount;
    }

    if (scene.debugOverlay.visible && (lastChunkStatsUpdateSeconds < 0.0f || scene.timeSeconds - lastChunkStatsUpdateSeconds >= 0.25f)) {
        cachedChunkDebugStats = chunkManager.debugStats();
        lastChunkStatsUpdateSeconds = scene.timeSeconds;
    }

    const double t = (double)scene.timeSeconds;

    const RenderCameraData& cam = scene.camera;

    ShaderLayout::CameraUBO camUbo{};
    camUbo.view = cam.view;
    camUbo.proj = cam.proj;
    camUbo.camPos = cam.position;

    ShaderLayout::LightUBO lightUbo{};
    lightUbo.lightDir = scene.sun.direction;
    lightUbo.lightIntensity = scene.sun.intensity;
    lightUbo.lightColor = scene.sun.color;
    lightUbo.exposure = scene.exposure;
    makeCascadeViewProjections(scene, lightUbo.cascadeViewProj, lightUbo.cascadeSplits, lightUbo.cascadeDepthRanges);
    // Use the same blend fraction used to expand each following cascade's slice.
    lightUbo.cascadeBlendParams = glm::vec4(std::max(scene.camera.nearPlane, 0.01f), kCascadeBlendFraction,
                                            isSrgbSwapchainFormat(vk.swapchainFormat()) ? 0.0f : 1.0f, float(scene.shadowDebugMode));
    lightUbo.fogColor = glm::vec4(0.39f, 0.53f, 0.67f, 1.0f);
    lightUbo.fogParams = glm::vec4(58.0f, 190.0f, 1.0f, 0.0f);
    lightUbo.lightViewProj = lightUbo.cascadeViewProj[0];  // Compatibility alias.

    std::memcpy(frames[fi].cameraUboMapped, &camUbo, sizeof(camUbo));
    std::memcpy(frames[fi].lightUboMapped, &lightUbo, sizeof(lightUbo));
    const glm::mat4 identityTransform(1.0f);
    const uint32_t transformCount = static_cast<uint32_t>(std::min<size_t>(scene.transforms.size(), kMaxTransforms));
    if (transformCount > 0)
        std::memcpy(frames[fi].transformSsboMapped, scene.transforms.data(), sizeof(glm::mat4) * transformCount);
    else
        std::memcpy(frames[fi].transformSsboMapped, &identityTransform, sizeof(identityTransform));

    VkClearValue cclear{};
    cclear.color = { { 0.05f, 0.06f, 0.08f, 1.0f } };

    VkClearValue dclear{};
    dclear.depthStencil = { 1.0f, 0 };

    RenderGraph::ImageHandle gtaoRawImage{};
    RenderGraph::ImageHandle gtaoBlurHImage{};
    RenderGraph::ImageHandle gtaoBlurVImage{};
    RenderGraph::ImageHandle gtaoFullImage{};
    VkExtent2D gtaoHalfExtent{ std::max(1u, (ext.width + 1u) / 2u), std::max(1u, (ext.height + 1u) / 2u) };

    if (gtaoEnabled) {
        const VkFormat aoFormat = vk.gtaoStorageFormat();
        const VkImageUsageFlags aoUsage = vk.gtaoImageUsage();
        gtaoRawImage = graph.createTransientImage2D(vk, "GTAO raw half", aoFormat, gtaoHalfExtent, aoUsage);
        gtaoBlurHImage = graph.createTransientImage2D(vk, "GTAO horizontal blur", aoFormat, gtaoHalfExtent, aoUsage);
        gtaoBlurVImage = graph.createTransientImage2D(vk, "GTAO vertical blur", aoFormat, gtaoHalfExtent, aoUsage);
        gtaoFullImage = graph.createTransientImage2D(vk, "GTAO full resolution", aoFormat, ext, aoUsage);

        const VkDescriptorImageInfo depthSampleInfo{ gtaoDepthSampler, graph.imageView(graph.depth(), RenderGraph::ImageUse::SampledDepth),
                                                     VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
        const VkDescriptorImageInfo rawStorageInfo{ VK_NULL_HANDLE, graph.imageView(gtaoRawImage, RenderGraph::ImageUse::Storage),
                                                    VK_IMAGE_LAYOUT_GENERAL };
        VkWriteDescriptorSet gtaoWrites[2]{};
        gtaoWrites[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        gtaoWrites[0].dstSet = frames[fi].gtaoSet;
        gtaoWrites[0].dstBinding = 0;
        gtaoWrites[0].descriptorCount = 1;
        gtaoWrites[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        gtaoWrites[0].pImageInfo = &depthSampleInfo;
        gtaoWrites[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        gtaoWrites[1].dstSet = frames[fi].gtaoSet;
        gtaoWrites[1].dstBinding = 1;
        gtaoWrites[1].descriptorCount = 1;
        gtaoWrites[1].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        gtaoWrites[1].pImageInfo = &rawStorageInfo;
        vkUpdateDescriptorSets(vk.device(), 2, gtaoWrites, 0, nullptr);

        auto updateFilterSet = [&](VkDescriptorSet set, RenderGraph::ImageHandle inputImage, RenderGraph::ImageHandle outputImage) {
            VkDescriptorImageInfo inputAoInfo{ gtaoAoSampler, graph.imageView(inputImage, RenderGraph::ImageUse::Sampled),
                                               VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo filterDepthInfo{ gtaoDepthSampler, graph.imageView(graph.depth(), RenderGraph::ImageUse::SampledDepth),
                                                   VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL };
            VkDescriptorImageInfo outputInfo{ VK_NULL_HANDLE, graph.imageView(outputImage, RenderGraph::ImageUse::Storage),
                                              VK_IMAGE_LAYOUT_GENERAL };
            VkWriteDescriptorSet writes[3]{};
            writes[0] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[0].dstSet = set;
            writes[0].dstBinding = 0;
            writes[0].descriptorCount = 1;
            writes[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[0].pImageInfo = &inputAoInfo;
            writes[1] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[1].dstSet = set;
            writes[1].dstBinding = 1;
            writes[1].descriptorCount = 1;
            writes[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
            writes[1].pImageInfo = &filterDepthInfo;
            writes[2] = { VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
            writes[2].dstSet = set;
            writes[2].dstBinding = 2;
            writes[2].descriptorCount = 1;
            writes[2].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
            writes[2].pImageInfo = &outputInfo;
            vkUpdateDescriptorSets(vk.device(), 3, writes, 0, nullptr);
        };
        updateFilterSet(frames[fi].gtaoBlurHSet, gtaoRawImage, gtaoBlurHImage);
        updateFilterSet(frames[fi].gtaoBlurVSet, gtaoBlurHImage, gtaoBlurVImage);
        updateFilterSet(frames[fi].gtaoUpsampleSet, gtaoBlurVImage, gtaoFullImage);

        VkDescriptorImageInfo finalAoInfo{ gtaoAoSampler, graph.imageView(gtaoFullImage, RenderGraph::ImageUse::Sampled),
                                           VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet frameAoWrite{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        frameAoWrite.dstSet = frames[fi].frameSet;
        frameAoWrite.dstBinding = ShaderLayout::BIND_GTAO;
        frameAoWrite.descriptorCount = 1;
        frameAoWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        frameAoWrite.pImageInfo = &finalAoInfo;
        vkUpdateDescriptorSets(vk.device(), 1, &frameAoWrite, 0, nullptr);
    } else {
        VkDescriptorImageInfo fallbackAoInfo{ whiteAoTexture.sampler, whiteAoTexture.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        VkWriteDescriptorSet fallbackWrite{ VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET };
        fallbackWrite.dstSet = frames[fi].frameSet;
        fallbackWrite.dstBinding = ShaderLayout::BIND_GTAO;
        fallbackWrite.descriptorCount = 1;
        fallbackWrite.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        fallbackWrite.pImageInfo = &fallbackAoInfo;
        vkUpdateDescriptorSets(vk.device(), 1, &fallbackWrite, 0, nullptr);
    }

    graph.addPass(
        "sky", RenderGraph::PassType::Graphics,
        [&](RenderGraph::PassBuilder& b) {
            b.colorAttachment(graph.backbuffer(), VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, cclear);
        },
        [&](VkCommandBuffer pcmd) {
            vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, skyPipeline);

            struct SkyPC {
                float camForward[3];
                float tanHalfFov;
                float camRight[3];
                float aspect;
                float camUp[3];
                float time;
                float sunDir[3];
                float _pad;
            } pc{};

            const glm::vec3 f = cam.forward;
            const glm::vec3 r = cam.right;
            const glm::vec3 u = cam.up;

            pc.camForward[0] = f.x;
            pc.camForward[1] = f.y;
            pc.camForward[2] = f.z;
            pc.camRight[0] = r.x;
            pc.camRight[1] = r.y;
            pc.camRight[2] = r.z;
            pc.camUp[0] = u.x;
            pc.camUp[1] = u.y;
            pc.camUp[2] = u.z;
            pc.tanHalfFov = std::tan(scene.camera.fovRadians * 0.5f);
            pc.aspect = aspect;
            pc.time = (float)t;
            pc.sunDir[0] = scene.sun.direction.x;
            pc.sunDir[1] = scene.sun.direction.y;
            pc.sunDir[2] = scene.sun.direction.z;
            pc._pad = isSrgbSwapchainFormat(vk.swapchainFormat()) ? 0.0f : 1.0f;

            vkCmdPushConstants(pcmd, skyLayout, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(SkyPC), &pc);
            vkCmdDraw(pcmd, 3, 1, 0, 0);
        });

    graph.addPass(
        "directional-shadow-depth", RenderGraph::PassType::Manual, [](RenderGraph::PassBuilder&) {},
        [&](VkCommandBuffer pcmd) {
            // Directional shadow depth pass. It is recorded before the color pass
            // in the same graph callback so the explicit image barriers below
            // establish write->sample visibility.
            VkImageMemoryBarrier2 toDepth{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
            toDepth.srcStageMask =
                shadowImageLayout == VK_IMAGE_LAYOUT_UNDEFINED ? VK_PIPELINE_STAGE_2_NONE : VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            toDepth.srcAccessMask = shadowImageLayout == VK_IMAGE_LAYOUT_UNDEFINED ? 0 : VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            toDepth.dstStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            toDepth.dstAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            toDepth.oldLayout = shadowImageLayout;
            toDepth.newLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            toDepth.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toDepth.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toDepth.image = shadowImage;
            toDepth.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kShadowCascadeCount };
            VkDependencyInfo toDepthDep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
            toDepthDep.imageMemoryBarrierCount = 1;
            toDepthDep.pImageMemoryBarriers = &toDepth;
            vk.cmdPipelineBarrier2(pcmd, toDepthDep);

            VkViewport shadowVp{ 0.0f, 0.0f, float(kShadowResolution), float(kShadowResolution), 0.0f, 1.0f };
            VkRect2D shadowSc{ { 0, 0 }, { kShadowResolution, kShadowResolution } };
            vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowPipeline);
            vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowLayout, 0, 1, &frames[fi].frameSet, 0, nullptr);
            const VkDescriptorSet voxelMaterialSet = gpuMaterials.front().descriptorSet;
            vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, shadowLayout, 1, 1, &voxelMaterialSet, 0, nullptr);
            // Each cascade renders the resident caster set; rasterization clips
            // against its light-space projection after the stable depth fit.
            for (uint32_t cascade = 0; cascade < kShadowCascadeCount; ++cascade) {
                const glm::mat4& shadowVP = lightUbo.cascadeViewProj[cascade];
                VkRenderingAttachmentInfo shadowDepthAtt{ VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO };
                shadowDepthAtt.imageView = shadowLayerViews[cascade];
                shadowDepthAtt.imageLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
                shadowDepthAtt.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
                shadowDepthAtt.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
                shadowDepthAtt.clearValue.depthStencil = { 1.0f, 0 };
                VkRenderingInfo shadowRendering{ VK_STRUCTURE_TYPE_RENDERING_INFO };
                shadowRendering.renderArea = { { 0, 0 }, { kShadowResolution, kShadowResolution } };
                shadowRendering.layerCount = 1;
                shadowRendering.pDepthAttachment = &shadowDepthAtt;
                vk.beginRendering(pcmd, shadowRendering);
                vkCmdSetViewport(pcmd, 0, 1, &shadowVp);
                vkCmdSetScissor(pcmd, 0, 1, &shadowSc);
                vkCmdPushConstants(pcmd, shadowLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(glm::mat4), &shadowVP);
                drawShadowCasterChunks(pcmd);
                vk.endRendering(pcmd);
            }

            VkImageMemoryBarrier2 toSample{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
            // Depth writes can execute in either early or late fragment tests.
            // Source both stages before exposing the shadow layers to fragment
            // shader sampling; sourcing only LATE_FRAGMENT_TESTS can miss early-Z
            // writes on implementations that perform them before the fragment shader.
            toSample.srcStageMask = VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
            toSample.srcAccessMask = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
            toSample.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
            toSample.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
            toSample.oldLayout = VK_IMAGE_LAYOUT_DEPTH_ATTACHMENT_OPTIMAL;
            toSample.newLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
            toSample.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSample.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
            toSample.image = shadowImage;
            toSample.subresourceRange = { VK_IMAGE_ASPECT_DEPTH_BIT, 0, 1, 0, kShadowCascadeCount };
            VkDependencyInfo toSampleDep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
            toSampleDep.imageMemoryBarrierCount = 1;
            toSampleDep.pImageMemoryBarriers = &toSample;
            vk.cmdPipelineBarrier2(pcmd, toSampleDep);
            shadowImageLayout = VK_IMAGE_LAYOUT_DEPTH_STENCIL_READ_ONLY_OPTIMAL;
        });

    if (gtaoEnabled) {
        graph.addPass(
            "camera-depth-prepass", RenderGraph::PassType::Graphics,
            [&](RenderGraph::PassBuilder& b) {
                b.depthAttachment(graph.depth(), VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, dclear);
            },
            [&](VkCommandBuffer pcmd) {
                VkViewport depthVp{ 0.0f, 0.0f, float(ext.width), float(ext.height), 0.0f, 1.0f };
                vkCmdSetViewport(pcmd, 0, 1, &depthVp);
                vkCmdSetScissor(pcmd, 0, 1, &sc);
                vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, depthPrepassPipeline);
                vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &frames[fi].frameSet, 0, nullptr);
                const VkDescriptorSet materialSet = gpuMaterials.front().descriptorSet;
                vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &materialSet, 0, nullptr);
                drawVisibleVoxelChunks(pcmd, cameraFrustum);
            });

        const glm::mat4 invProjection = glm::inverse(scene.camera.proj);
        GtaoPushConstants gtaoPc{};
        gtaoPc.invProjection = invProjection;
        gtaoPc.fullResolution = glm::vec2(float(ext.width), float(ext.height));
        gtaoPc.aoResolution = glm::vec2(float(gtaoHalfExtent.width), float(gtaoHalfExtent.height));
        gtaoPc.sampleRadiusPixels = Engine::Render::kGtaoSampleRadiusPixels;
        gtaoPc.radiusWorld = Engine::Render::kGtaoRadiusWorld;
        gtaoPc.bias = Engine::Render::kGtaoBias;
        gtaoPc.intensity = Engine::Render::kGtaoIntensity;
        gtaoPc.minimumVisibility = Engine::Render::kGtaoMinimumRawVisibility;
        gtaoPc.nearSampleExponent = Engine::Render::kGtaoNearSampleExponent;
        gtaoPc.contactGain = Engine::Render::kGtaoContactGain;
        gtaoPc.directionCount = Engine::Render::kGtaoDirectionCount;
        gtaoPc.stepCount = Engine::Render::kGtaoStepCount;

        graph.addPass(
            "gtao-horizon-half-resolution", RenderGraph::PassType::Compute,
            [&](RenderGraph::PassBuilder& b) {
                b.readImage(graph.depth(), RenderGraph::ImageUse::SampledDepth);
                b.writeImage(gtaoRawImage, RenderGraph::ImageUse::Storage);
            },
            [&](VkCommandBuffer pcmd) {
                vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoPipeline);
                vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoPipelineLayout, 0, 1, &frames[fi].gtaoSet, 0, nullptr);
                vkCmdPushConstants(pcmd, gtaoPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(gtaoPc), &gtaoPc);
                vkCmdDispatch(pcmd, (gtaoHalfExtent.width + 7u) / 8u, (gtaoHalfExtent.height + 7u) / 8u, 1);
            });

        auto addBlurPass = [&](const char* name, RenderGraph::ImageHandle input, RenderGraph::ImageHandle output,
                               VkDescriptorSet descriptorSet, glm::ivec2 direction) {
            graph.addPass(
                name, RenderGraph::PassType::Compute,
                [&](RenderGraph::PassBuilder& b) {
                    b.readImage(input, RenderGraph::ImageUse::Sampled);
                    b.readImage(graph.depth(), RenderGraph::ImageUse::SampledDepth);
                    b.writeImage(output, RenderGraph::ImageUse::Storage);
                },
                [&, descriptorSet, direction](VkCommandBuffer pcmd) {
                    GtaoBlurPushConstants pc{};
                    pc.invProjection = invProjection;
                    pc.direction = direction;
                    pc.aoSize = glm::ivec2(int(gtaoHalfExtent.width), int(gtaoHalfExtent.height));
                    pc.fullResolution = glm::vec2(float(ext.width), float(ext.height));
                    pc.depthSigma = Engine::Render::kGtaoDepthSigma;
                    pc.nearPlane = scene.camera.nearPlane;
                    pc.farPlane = scene.camera.farPlane;
                    vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoBlurPipeline);
                    vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoFilterPipelineLayout, 0, 1, &descriptorSet, 0,
                                            nullptr);
                    vkCmdPushConstants(pcmd, gtaoFilterPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
                    vkCmdDispatch(pcmd, (gtaoHalfExtent.width + 7u) / 8u, (gtaoHalfExtent.height + 7u) / 8u, 1);
                });
        };
        addBlurPass("gtao-bilateral-blur-horizontal", gtaoRawImage, gtaoBlurHImage, frames[fi].gtaoBlurHSet, { 1, 0 });
        addBlurPass("gtao-bilateral-blur-vertical", gtaoBlurHImage, gtaoBlurVImage, frames[fi].gtaoBlurVSet, { 0, 1 });

        graph.addPass(
            "gtao-edge-aware-upsample-full-resolution", RenderGraph::PassType::Compute,
            [&](RenderGraph::PassBuilder& b) {
                b.readImage(gtaoBlurVImage, RenderGraph::ImageUse::Sampled);
                b.readImage(graph.depth(), RenderGraph::ImageUse::SampledDepth);
                b.writeImage(gtaoFullImage, RenderGraph::ImageUse::Storage);
            },
            [&](VkCommandBuffer pcmd) {
                GtaoUpsamplePushConstants pc{};
                pc.invProjection = invProjection;
                pc.fullSize = glm::ivec2(int(ext.width), int(ext.height));
                pc.halfSize = glm::ivec2(int(gtaoHalfExtent.width), int(gtaoHalfExtent.height));
                pc.depthSigma = Engine::Render::kGtaoDepthSigma;
                pc.nearPlane = scene.camera.nearPlane;
                pc.farPlane = scene.camera.farPlane;
                vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoUpsamplePipeline);
                vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_COMPUTE, gtaoFilterPipelineLayout, 0, 1, &frames[fi].gtaoUpsampleSet,
                                        0, nullptr);
                vkCmdPushConstants(pcmd, gtaoFilterPipelineLayout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(pc), &pc);
                vkCmdDispatch(pcmd, (ext.width + 7u) / 8u, (ext.height + 7u) / 8u, 1);
            });
    }

    graph.addPass(
        "opaque", RenderGraph::PassType::Graphics,
        [&](RenderGraph::PassBuilder& b) {
            b.colorAttachment(graph.backbuffer(), VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE);
            if (gtaoEnabled) {
                b.readImage(gtaoFullImage, RenderGraph::ImageUse::Sampled);
                b.depthAttachment(graph.depth(), VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE);
            } else {
                b.depthAttachment(graph.depth(), VK_ATTACHMENT_LOAD_OP_CLEAR, VK_ATTACHMENT_STORE_OP_STORE, dclear);
            }
        },
        [&](VkCommandBuffer pcmd) {
            VkViewport mainVp{ 0.0f, 0.0f, float(ext.width), float(ext.height), 0.0f, 1.0f };
            vkCmdSetViewport(pcmd, 0, 1, &mainVp);
            vkCmdSetScissor(pcmd, 0, 1, &sc);
            vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshPipeline);

            vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 0, 1, &frames[fi].frameSet, 0, nullptr);
            const VkDescriptorSet materialSet = gpuMaterials.front().descriptorSet;
            vkCmdBindDescriptorSets(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, meshLayout, 1, 1, &materialSet, 0, nullptr);
            drawVisibleVoxelChunks(pcmd, cameraFrustum);

            // The starter voxel set currently contains opaque/cutout blocks.
            // A dedicated transparent chunk range will be added with voxel water.
        });

    if (scene.debugOverlay.visible && debugOverlayPipeline && debugOverlayFrames[fi].mapped) {
        using Engine::Render::Debug::Color;
        debugOverlayBuilder.clear();
        debugOverlayBuilder.reserve(90000);
        constexpr Color panel{ 0.018f, 0.025f, 0.040f, 0.88f };
        constexpr Color header{ 0.045f, 0.085f, 0.125f, 0.96f };
        constexpr Color section{ 0.30f, 0.82f, 0.95f, 1.0f };
        constexpr Color body{ 0.86f, 0.91f, 0.96f, 1.0f };
        constexpr Color muted{ 0.56f, 0.66f, 0.75f, 1.0f };
        constexpr Color good{ 0.40f, 0.92f, 0.62f, 1.0f };
        constexpr Color warning{ 1.0f, 0.76f, 0.34f, 1.0f };
        constexpr Color bad{ 1.0f, 0.39f, 0.36f, 1.0f };
        constexpr float x = 12.0f;
        constexpr float y = 12.0f;
        constexpr float panelWidth = 560.0f;
        constexpr float panelHeight = 414.0f;
        constexpr float textScale = 1.42f;
        constexpr float row = 16.0f;

        debugOverlayBuilder.addRect(x, y, panelWidth, panelHeight, panel);
        debugOverlayBuilder.addRect(x, y, panelWidth, 28.0f, header);
        debugOverlayBuilder.addText(x + 12.0f, y + 8.0f, "CSOS VOXEL ENGINE | LIVE DIAGNOSTICS", textScale, section);
        debugOverlayBuilder.addText(x + panelWidth - 68.0f, y + 8.0f, "F3 HIDE", textScale, muted);

        const auto addLine = [&](float lineY, const std::string& value, Color color) {
            debugOverlayBuilder.addText(x + 12.0f, lineY, value, textScale, color);
        };
        const auto fixed = [](double value, int precision = 1) {
            std::ostringstream stream;
            stream << std::fixed << std::setprecision(precision) << value;
            return stream.str();
        };
        const float lineStart = y + 39.0f;
        addLine(lineStart, "PERFORMANCE", section);
        addLine(lineStart + row,
                "FPS " + fixed(scene.debugOverlay.fps, 1) + "   FRAME " + fixed(scene.debugOverlay.frameTimeMs, 2) + " MS   P95 " +
                    fixed(scene.debugOverlay.p95FrameTimeMs, 2) + " MS",
                good);

        constexpr float graphX = x + 12.0f;
        constexpr float graphY = y + 82.0f;
        constexpr float graphWidth = panelWidth - 24.0f;
        constexpr float graphHeight = 31.0f;
        debugOverlayBuilder.addRect(graphX, graphY, graphWidth, graphHeight, { 0.045f, 0.060f, 0.078f, 0.98f });
        const std::uint32_t sampleCount =
            std::min<std::uint32_t>(scene.debugOverlay.historyCount, static_cast<std::uint32_t>(DebugOverlayFrameData::HistoryCapacity));
        if (sampleCount > 0) {
            const float slotWidth = graphWidth / static_cast<float>(DebugOverlayFrameData::HistoryCapacity);
            const float barWidth = std::max(1.0f, slotWidth - 1.0f);
            const float maxMs = 40.0f;
            const float usableHeight = graphHeight - 3.0f;
            const std::uint32_t oldest =
                (scene.debugOverlay.historyWriteIndex + static_cast<std::uint32_t>(DebugOverlayFrameData::HistoryCapacity) - sampleCount) %
                static_cast<std::uint32_t>(DebugOverlayFrameData::HistoryCapacity);
            for (std::uint32_t i = 0; i < sampleCount; ++i) {
                const std::uint32_t index = (oldest + i) % static_cast<std::uint32_t>(DebugOverlayFrameData::HistoryCapacity);
                const float valueMs = std::clamp(scene.debugOverlay.frameTimeHistoryMs[index], 0.0f, maxMs);
                const float barHeight = std::max(1.0f, (valueMs / maxMs) * usableHeight);
                const Color color = valueMs <= (1000.0f / 60.0f) ? good : (valueMs <= 25.0f ? warning : bad);
                debugOverlayBuilder.addRect(graphX + static_cast<float>(i) * slotWidth, graphY + graphHeight - barHeight - 1.0f, barWidth,
                                            barHeight, color);
            }
        }
        const float sixtyFpsY = graphY + graphHeight - (1000.0f / 60.0f / 40.0f) * (graphHeight - 3.0f);
        debugOverlayBuilder.addRect(graphX, sixtyFpsY, graphWidth, 0.8f, { 0.50f, 0.66f, 0.95f, 0.72f });

        const float y0 = y + 120.0f;
        addLine(y0, "RENDER", section);
        std::size_t shadowDrawCalls = residentGpuChunks * kShadowCascadeCount;
        std::size_t depthDrawCalls = gtaoEnabled ? visibleGpuChunks : 0u;
        addLine(y0 + row,
                "RES " + std::to_string(ext.width) + " X " + std::to_string(ext.height) + "   OPAQUE " + std::to_string(visibleGpuChunks) +
                    "   DEPTH " + std::to_string(depthDrawCalls) + "   SHADOW " + std::to_string(shadowDrawCalls),
                body);
        addLine(y0 + row * 2.0f,
                "CHUNKS VISIBLE " + std::to_string(visibleGpuChunks) + " / GPU " + std::to_string(residentGpuChunks) + " / ACTIVE " +
                    std::to_string(cachedChunkDebugStats.activeChunks),
                body);
        addLine(y0 + row * 3.0f,
                "TRIANGLES " + fixed(static_cast<double>(visibleTriangles) / 1000.0, 1) + "K VISIBLE / " +
                    fixed(static_cast<double>(voxelTriangleCount) / 1000.0, 1) + "K RESIDENT",
                body);
        addLine(y0 + row * 4.0f,
                "VERTICES " + fixed(static_cast<double>(visibleVertices) / 1000.0, 1) + "K VISIBLE / " +
                    fixed(static_cast<double>(residentVertices) / 1000.0, 1) + "K RESIDENT",
                body);
        addLine(y0 + row * 5.0f, "GEOMETRY MEMORY " + fixed(static_cast<double>(residentGeometryBytes) / (1024.0 * 1024.0), 2) + " MB",
                muted);
        addLine(y0 + row * 6.0f, "STREAMING / WORLD", section);
        addLine(y0 + row * 7.0f,
                "ACTIVE CHUNKS " + std::to_string(cachedChunkDebugStats.activeChunks) + "   CACHED " +
                    std::to_string(cachedChunkDebugStats.cachedChunks) + "   DIRTY " + std::to_string(cachedChunkDebugStats.dirtyChunks),
                body);
        addLine(y0 + row * 8.0f, "NON-AIR BLOCKS " + std::to_string(cachedChunkDebugStats.activeBlocks), body);
        addLine(y0 + row * 9.0f,
                "MESH Q " + std::to_string(cachedChunkDebugStats.queuedMeshJobs) + "   RUN " +
                    std::to_string(cachedChunkDebugStats.runningMeshJobs) + "   DONE " +
                    std::to_string(cachedChunkDebugStats.completedMeshJobs) + "   WORKERS " +
                    std::to_string(cachedChunkDebugStats.workerCount),
                muted);
        addLine(y0 + row * 10.0f, "CAMERA", section);
        addLine(y0 + row * 11.0f,
                "POSITION X " + fixed(scene.camera.position.x, 2) + " Y " + fixed(scene.camera.position.y, 2) + " Z " +
                    fixed(scene.camera.position.z, 2),
                body);
        const Engine::Voxel::Int3 cameraChunk{
            Engine::Voxel::floorDiv(static_cast<int>(std::floor(scene.camera.position.x)), Engine::Voxel::ChunkSize),
            Engine::Voxel::floorDiv(static_cast<int>(std::floor(scene.camera.position.y)), Engine::Voxel::ChunkSize),
            Engine::Voxel::floorDiv(static_cast<int>(std::floor(scene.camera.position.z)), Engine::Voxel::ChunkSize)
        };
        addLine(y0 + row * 12.0f,
                "CHUNK " + std::to_string(cameraChunk.x) + ", " + std::to_string(cameraChunk.y) + ", " + std::to_string(cameraChunk.z) +
                    "   FOV " + fixed(glm::degrees(scene.camera.fovRadians), 1) + " DEG",
                body);
        addLine(y0 + row * 13.0f, "GPU " + gpuDeviceName.substr(0, 52), muted);
        const char* shadowMode = "NORMAL";
        switch (scene.shadowDebugMode) {
            case 1:
                shadowMode = "CASCADE";
                break;
            case 2:
                shadowMode = "SHADOW";
                break;
            case 3:
                shadowMode = "GTAO";
                break;
            default:
                break;
        }
        addLine(y0 + row * 14.0f, std::string("FEATURES CSM 4-CASCADE  GTAO ") + (gtaoEnabled ? "ON" : "OFF") + "  F8 " + shadowMode,
                section);
        addLine(y0 + row * 15.0f, "F3 TOGGLE OVERLAY  |  F8 CYCLE RENDER DIAGNOSTICS", muted);

        const auto& overlayVertices = debugOverlayBuilder.data();
        const std::size_t safeVertexCount = std::min(overlayVertices.size(), kDebugOverlayVertexCapacity);
        const std::size_t drawVertexCount = safeVertexCount - (safeVertexCount % 3u);
        if (overlayVertices.size() > kDebugOverlayVertexCapacity && !debugOverlayOverflowLogged) {
            CFGC_LOGF("Debug overlay exceeded its per-frame vertex capacity; remaining overlay geometry was clipped");
            debugOverlayOverflowLogged = true;
        }
        if (drawVertexCount > 0) {
            std::memcpy(debugOverlayFrames[fi].mapped, overlayVertices.data(), drawVertexCount * sizeof(Engine::Render::Debug::Vertex));
            graph.addPass(
                "debug-overlay", RenderGraph::PassType::Graphics,
                [&](RenderGraph::PassBuilder& b) {
                    b.colorAttachment(graph.backbuffer(), VK_ATTACHMENT_LOAD_OP_LOAD, VK_ATTACHMENT_STORE_OP_STORE);
                },
                [&, drawVertexCount](VkCommandBuffer pcmd) {
                    const VkViewport overlayViewport{
                        0.0f, 0.0f, static_cast<float>(ext.width), static_cast<float>(ext.height), 0.0f, 1.0f
                    };
                    const VkRect2D overlayScissor{ { 0, 0 }, ext };
                    vkCmdSetViewport(pcmd, 0, 1, &overlayViewport);
                    vkCmdSetScissor(pcmd, 0, 1, &overlayScissor);
                    vkCmdBindPipeline(pcmd, VK_PIPELINE_BIND_POINT_GRAPHICS, debugOverlayPipeline);
                    const VkDeviceSize offset = 0;
                    vkCmdBindVertexBuffers(pcmd, 0, 1, &debugOverlayFrames[fi].buffer, &offset);
                    const float viewportSize[2] = { static_cast<float>(ext.width), static_cast<float>(ext.height) };
                    vkCmdPushConstants(pcmd, debugOverlayLayout, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(viewportSize), viewportSize);
                    vkCmdDraw(pcmd, static_cast<std::uint32_t>(drawVertexCount), 1, 0, 0);
                });
        }
    }

    graph.execute(vk);
    graph.end(vk);
}

void Renderer::destroyPipelines(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    if (meshPipeline)
        vkDestroyPipeline(dev, meshPipeline, nullptr);
    if (depthPrepassPipeline)
        vkDestroyPipeline(dev, depthPrepassPipeline, nullptr);
    if (gtaoPipeline)
        vkDestroyPipeline(dev, gtaoPipeline, nullptr);
    if (gtaoBlurPipeline)
        vkDestroyPipeline(dev, gtaoBlurPipeline, nullptr);
    if (gtaoUpsamplePipeline)
        vkDestroyPipeline(dev, gtaoUpsamplePipeline, nullptr);
    if (gtaoPipelineLayout)
        vkDestroyPipelineLayout(dev, gtaoPipelineLayout, nullptr);
    if (gtaoFilterPipelineLayout)
        vkDestroyPipelineLayout(dev, gtaoFilterPipelineLayout, nullptr);
    if (shadowPipeline)
        vkDestroyPipeline(dev, shadowPipeline, nullptr);
    if (shadowLayout)
        vkDestroyPipelineLayout(dev, shadowLayout, nullptr);
    if (meshLayout)
        vkDestroyPipelineLayout(dev, meshLayout, nullptr);
    if (skyPipeline)
        vkDestroyPipeline(dev, skyPipeline, nullptr);
    if (skyLayout)
        vkDestroyPipelineLayout(dev, skyLayout, nullptr);
    if (debugOverlayPipeline)
        vkDestroyPipeline(dev, debugOverlayPipeline, nullptr);
    if (debugOverlayLayout)
        vkDestroyPipelineLayout(dev, debugOverlayLayout, nullptr);
    meshPipeline = {};
    depthPrepassPipeline = {};
    gtaoPipeline = {};
    gtaoBlurPipeline = {};
    gtaoUpsamplePipeline = {};
    gtaoPipelineLayout = {};
    gtaoFilterPipelineLayout = {};
    shadowPipeline = {};
    shadowLayout = {};
    meshLayout = {};
    skyPipeline = {};
    skyLayout = {};
    debugOverlayPipeline = {};
    debugOverlayLayout = {};
    lastSwapchainGen = ~0ull;
}

void Renderer::createPipelines(VulkanContext& vk)
{
    VkDevice dev = vk.device();

    VkDynamicState dyns[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn{ VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO };
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyns;

    VkPipelineViewportStateCreateInfo vp{ VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO };
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkPipelineInputAssemblyStateCreateInfo ia{ VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO };
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineMultisampleStateCreateInfo ms{ VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO };
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState att{};
    att.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
    cb.attachmentCount = 1;
    cb.pAttachments = &att;

    VkPipelineDepthStencilStateCreateInfo ds{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
    ds.depthTestEnable = VK_TRUE;
    ds.depthWriteEnable = VK_TRUE;
    ds.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

    const bool dynRender = vk.dynamicRenderingEnabled();

    VkPipelineRenderingCreateInfoKHR renderingInfo{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
    VkFormat colorFmt = vk.swapchainFormat();
    VkFormat depthFmt = vk.depthFormat();
    if (dynRender) {
        renderingInfo.colorAttachmentCount = 1;
        renderingInfo.pColorAttachmentFormats = &colorFmt;
        renderingInfo.depthAttachmentFormat = depthFmt;
    }

    VkPipelineRenderingCreateInfoKHR skyRenderingInfo = renderingInfo;
    if (dynRender) {
        skyRenderingInfo.depthAttachmentFormat = VK_FORMAT_UNDEFINED;
        skyRenderingInfo.stencilAttachmentFormat = VK_FORMAT_UNDEFINED;
    }

    {
        VkShaderModule vs = makeShader(vk, "shaders/sky.vert.spv");
        VkShaderModule fs = makeShader(vk, "shaders/sky.frag.spv");
        VkPipelineShaderStageCreateInfo stages[] = { shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                     shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };

        struct SkyPC {
            float camForward[3];
            float tanHalfFov;
            float camRight[3];
            float aspect;
            float camUp[3];
            float time;
            float sunDir[3];
            float _pad;
        };

        VkPushConstantRange pcr{};
        pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT;
        pcr.offset = 0;
        pcr.size = sizeof(SkyPC);

        VkPipelineLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pcr;
        vkCheck(vkCreatePipelineLayout(dev, &lci, nullptr, &skyLayout), "vkCreatePipelineLayout(sky)");

        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dyn;
        pci.layout = skyLayout;
        if (dynRender) {
            pci.pNext = &skyRenderingInfo;
            pci.renderPass = VK_NULL_HANDLE;
            pci.subpass = 0;
        } else {
            pci.renderPass = vk.renderPass();
            pci.subpass = 0;
        }
        vkCheck(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pci, nullptr, &skyPipeline), "vkCreateGraphicsPipelines(sky)");
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    {
        VkShaderModule vs = makeShader(vk, "shaders/mesh.vert.spv");
        VkShaderModule fs = makeShader(vk, "shaders/mesh.frag.spv");
        VkPipelineShaderStageCreateInfo stages[] = { shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                     shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };

        VkVertexInputBindingDescription bind{};
        bind.binding = 0;
        bind.stride = sizeof(Vertex);
        bind.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

        VkVertexInputAttributeDescription attrs[7]{};
        attrs[0].location = 0;
        attrs[0].binding = 0;
        attrs[0].format = VK_FORMAT_R32G32B32_SFLOAT;
        attrs[0].offset = offsetof(Vertex, pos);

        attrs[1].location = 1;
        attrs[1].binding = 0;
        attrs[1].format = VK_FORMAT_R32G32B32_SFLOAT;
        attrs[1].offset = offsetof(Vertex, nrm);

        attrs[2].location = 2;
        attrs[2].binding = 0;
        attrs[2].format = VK_FORMAT_R32G32_SFLOAT;
        attrs[2].offset = offsetof(Vertex, uv);

        attrs[3].location = 3;
        attrs[3].binding = 0;
        attrs[3].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attrs[3].offset = offsetof(Vertex, tangent);

        attrs[4].location = 4;
        attrs[4].binding = 0;
        attrs[4].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attrs[4].offset = offsetof(Vertex, color);

        attrs[5].location = 5;
        attrs[5].binding = 0;
        attrs[5].format = VK_FORMAT_R32_UINT;
        attrs[5].offset = offsetof(Vertex, textureTile);

        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &bind;

        attrs[6].location = 6;
        attrs[6].binding = 0;
        attrs[6].format = VK_FORMAT_R32_SFLOAT;
        attrs[6].offset = offsetof(Vertex, voxelAo);

        vi.vertexAttributeDescriptionCount = 7;
        vi.pVertexAttributeDescriptions = attrs;

        VkPipelineLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        VkDescriptorSetLayout setLayouts[2] = { frameSetLayout, materialSetLayout };
        lci.setLayoutCount = 2;
        lci.pSetLayouts = setLayouts;
        lci.pushConstantRangeCount = 0;
        lci.pPushConstantRanges = nullptr;
        vkCheck(vkCreatePipelineLayout(dev, &lci, nullptr, &meshLayout), "vkCreatePipelineLayout(mesh)");

        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        // Voxel surfaces are generated with explicit face winding. Keep both
        // orientations visible while cutout/transparent block variants mature.
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &ds;
        pci.pColorBlendState = &cb;
        pci.pDynamicState = &dyn;
        pci.layout = meshLayout;
        if (dynRender) {
            pci.pNext = &renderingInfo;
            pci.renderPass = VK_NULL_HANDLE;
            pci.subpass = 0;
        } else {
            pci.renderPass = vk.renderPass();
            pci.subpass = 0;
        }
        vkCheck(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pci, nullptr, &meshPipeline),
                "vkCreateGraphicsPipelines(mesh opaque/mask)");

        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    // Camera depth prepass. Voxel block surfaces are opaque in this starter
    // world, and the shared descriptor layout keeps the depth shader simple.
    {
        VkShaderModule vs = makeShader(vk, "shaders/depth.vert.spv");
        VkShaderModule fs = makeShader(vk, "shaders/depth.frag.spv");
        VkPipelineShaderStageCreateInfo stages[] = { shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                     shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };

        VkVertexInputBindingDescription binding{};
        binding.binding = 0;
        binding.stride = sizeof(Vertex);
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        VkVertexInputAttributeDescription attributes[2]{};
        attributes[0].location = 0;
        attributes[0].binding = 0;
        attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
        attributes[0].offset = offsetof(Vertex, pos);
        attributes[1].location = 2;
        attributes[1].binding = 0;
        attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
        attributes[1].offset = offsetof(Vertex, uv);
        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &binding;
        vi.vertexAttributeDescriptionCount = 2;
        vi.pVertexAttributeDescriptions = attributes;

        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        rs.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo depth{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        depth.depthTestEnable = VK_TRUE;
        depth.depthWriteEnable = VK_TRUE;
        depth.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;

        VkPipelineColorBlendStateCreateInfo noColour{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        noColour.attachmentCount = 0;
        noColour.pAttachments = nullptr;

        VkPipelineRenderingCreateInfoKHR rendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
        rendering.colorAttachmentCount = 0;
        rendering.pColorAttachmentFormats = nullptr;
        rendering.depthAttachmentFormat = vk.depthFormat();
        if (vk.depthFormat() == VK_FORMAT_D32_SFLOAT_S8_UINT || vk.depthFormat() == VK_FORMAT_D24_UNORM_S8_UINT)
            rendering.stencilAttachmentFormat = vk.depthFormat();

        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.pNext = &rendering;
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &depth;
        pci.pColorBlendState = &noColour;
        pci.pDynamicState = &dyn;
        pci.layout = meshLayout;
        pci.renderPass = VK_NULL_HANDLE;
        vkCheck(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pci, nullptr, &depthPrepassPipeline),
                "vkCreateGraphicsPipelines(camera depth prepass)");
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    // GTAO compute pipeline layouts are independent from the graphics frame set.
    if (gtaoEnabled) {
        VkPushConstantRange gtaoRange{};
        gtaoRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        gtaoRange.offset = 0;
        gtaoRange.size = sizeof(GtaoPushConstants);
        VkPipelineLayoutCreateInfo gtaoLayoutInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        gtaoLayoutInfo.setLayoutCount = 1;
        gtaoLayoutInfo.pSetLayouts = &gtaoSetLayout;
        gtaoLayoutInfo.pushConstantRangeCount = 1;
        gtaoLayoutInfo.pPushConstantRanges = &gtaoRange;
        vkCheck(vkCreatePipelineLayout(dev, &gtaoLayoutInfo, nullptr, &gtaoPipelineLayout), "vkCreatePipelineLayout(GTAO)");

        VkPushConstantRange filterRange{};
        filterRange.stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
        filterRange.offset = 0;
        filterRange.size = sizeof(GtaoBlurPushConstants);
        VkPipelineLayoutCreateInfo filterLayoutInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        filterLayoutInfo.setLayoutCount = 1;
        filterLayoutInfo.pSetLayouts = &gtaoFilterSetLayout;
        filterLayoutInfo.pushConstantRangeCount = 1;
        filterLayoutInfo.pPushConstantRanges = &filterRange;
        vkCheck(vkCreatePipelineLayout(dev, &filterLayoutInfo, nullptr, &gtaoFilterPipelineLayout), "vkCreatePipelineLayout(GTAO filter)");

        const bool useR32 = vk.gtaoStorageFormat() == VK_FORMAT_R32_SFLOAT;
        auto createCompute = [&](const char* baseName, VkPipelineLayout layout, VkPipeline& pipeline) {
            std::string path = std::string("shaders/") + baseName + (useR32 ? ".r32.spv" : ".spv");
            VkShaderModule module = makeShader(vk, path.c_str());
            VkPipelineShaderStageCreateInfo stage = shaderStage(VK_SHADER_STAGE_COMPUTE_BIT, module);
            VkComputePipelineCreateInfo ci{ VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO };
            ci.stage = stage;
            ci.layout = layout;
            VkResult result = vkCreateComputePipelines(dev, VK_NULL_HANDLE, 1, &ci, nullptr, &pipeline);
            vkDestroyShaderModule(dev, module, nullptr);
            vkCheck(result, "vkCreateComputePipelines(GTAO)");
        };
        createCompute("gtao.comp", gtaoPipelineLayout, gtaoPipeline);
        createCompute("gtao_blur.comp", gtaoFilterPipelineLayout, gtaoBlurPipeline);
        createCompute("gtao_upsample.comp", gtaoFilterPipelineLayout, gtaoUpsamplePipeline);
        CFGC_LOGF("[GTAO] Depth prepass + horizon, bilateral blur, and upsample pipelines created (%s)",
                  useR32 ? "R32_SFLOAT" : "R16_SFLOAT");
    }

    // Depth-only directional shadow pipeline (dynamic rendering path).
    {
        if (!vk.dynamicRenderingEnabled())
            throw std::runtime_error("Directional shadow pass currently requires Vulkan dynamic rendering");
        VkShaderModule vs = makeShader(vk, "shaders/shadow.vert.spv");
        VkShaderModule fs = makeShader(vk, "shaders/shadow.frag.spv");
        VkPipelineShaderStageCreateInfo stages[] = { shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                     shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };
        VkDescriptorSetLayout setLayouts[] = { frameSetLayout, materialSetLayout };
        VkPushConstantRange pcr{};
        pcr.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pcr.offset = 0;
        pcr.size = sizeof(glm::mat4);
        VkPipelineLayoutCreateInfo lci{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        lci.setLayoutCount = 2;
        lci.pSetLayouts = setLayouts;
        lci.pushConstantRangeCount = 1;
        lci.pPushConstantRanges = &pcr;
        vkCheck(vkCreatePipelineLayout(dev, &lci, nullptr, &shadowLayout), "vkCreatePipelineLayout(shadow)");
        VkVertexInputBindingDescription b{};
        b.binding = 0;
        b.stride = sizeof(Vertex);
        b.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        VkVertexInputAttributeDescription a[2]{};
        a[0].location = 0;
        a[0].binding = 0;
        a[0].format = VK_FORMAT_R32G32B32_SFLOAT;
        a[0].offset = offsetof(Vertex, pos);
        a[1].location = 2;
        a[1].binding = 0;
        a[1].format = VK_FORMAT_R32G32_SFLOAT;
        a[1].offset = offsetof(Vertex, uv);
        VkPipelineVertexInputStateCreateInfo vi{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vi.vertexBindingDescriptionCount = 1;
        vi.pVertexBindingDescriptions = &b;
        vi.vertexAttributeDescriptionCount = 2;
        vi.pVertexAttributeDescriptions = a;
        VkPipelineRasterizationStateCreateInfo rs{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        rs.polygonMode = VK_POLYGON_MODE_FILL;
        rs.cullMode = VK_CULL_MODE_NONE;
        rs.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        // Apply a modest caster-side slope bias to move the stored depth away
        // from the receiver and suppress self-shadow acne on large voxel faces.
        // A smaller world-space receiver bias remains in mesh.frag; the two
        // biases serve different purposes and are tuned together.
        rs.depthBiasEnable = VK_TRUE;
        rs.depthBiasConstantFactor = 1.0f;
        rs.depthBiasSlopeFactor = 1.5f;
        rs.depthBiasClamp = 0.0f;
        rs.lineWidth = 1.0f;
        VkPipelineDepthStencilStateCreateInfo dss{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        dss.depthTestEnable = VK_TRUE;
        dss.depthWriteEnable = VK_TRUE;
        dss.depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL;
        VkPipelineRenderingCreateInfoKHR ri{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
        ri.depthAttachmentFormat = VK_FORMAT_D32_SFLOAT;
        VkPipelineColorBlendStateCreateInfo shadowBlend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        shadowBlend.attachmentCount = 0;
        shadowBlend.pAttachments = nullptr;
        VkGraphicsPipelineCreateInfo pci{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pci.pNext = &ri;
        pci.stageCount = 2;
        pci.pStages = stages;
        pci.pVertexInputState = &vi;
        pci.pInputAssemblyState = &ia;
        pci.pViewportState = &vp;
        pci.pRasterizationState = &rs;
        pci.pMultisampleState = &ms;
        pci.pDepthStencilState = &dss;
        pci.pColorBlendState = &shadowBlend;
        pci.pDynamicState = &dyn;
        pci.layout = shadowLayout;
        pci.renderPass = VK_NULL_HANDLE;
        vkCheck(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pci, nullptr, &shadowPipeline), "vkCreateGraphicsPipelines(shadow)");
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    // Lightweight in-engine diagnostics HUD. It uses a tiny bitmap font made
    // from colored triangles, so it has no external GUI-library dependency.
    {
        if (!vk.dynamicRenderingEnabled())
            throw std::runtime_error("Debug overlay requires Vulkan dynamic rendering");
        VkShaderModule vs = makeShader(vk, "shaders/debug_overlay.vert.spv");
        VkShaderModule fs = makeShader(vk, "shaders/debug_overlay.frag.spv");
        VkPipelineShaderStageCreateInfo stages[] = { shaderStage(VK_SHADER_STAGE_VERTEX_BIT, vs),
                                                     shaderStage(VK_SHADER_STAGE_FRAGMENT_BIT, fs) };

        VkPushConstantRange pushRange{};
        pushRange.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
        pushRange.offset = 0;
        pushRange.size = sizeof(float) * 2u;
        VkPipelineLayoutCreateInfo layoutInfo{ VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO };
        layoutInfo.pushConstantRangeCount = 1;
        layoutInfo.pPushConstantRanges = &pushRange;
        vkCheck(vkCreatePipelineLayout(dev, &layoutInfo, nullptr, &debugOverlayLayout), "vkCreatePipelineLayout(debug overlay)");

        VkVertexInputBindingDescription binding{};
        binding.binding = 0;
        binding.stride = sizeof(Engine::Render::Debug::Vertex);
        binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
        VkVertexInputAttributeDescription attributes[2]{};
        attributes[0].location = 0;
        attributes[0].binding = 0;
        attributes[0].format = VK_FORMAT_R32G32_SFLOAT;
        attributes[0].offset = offsetof(Engine::Render::Debug::Vertex, x);
        attributes[1].location = 1;
        attributes[1].binding = 0;
        attributes[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
        attributes[1].offset = offsetof(Engine::Render::Debug::Vertex, r);
        VkPipelineVertexInputStateCreateInfo vertexInput{ VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO };
        vertexInput.vertexBindingDescriptionCount = 1;
        vertexInput.pVertexBindingDescriptions = &binding;
        vertexInput.vertexAttributeDescriptionCount = 2;
        vertexInput.pVertexAttributeDescriptions = attributes;

        VkPipelineRasterizationStateCreateInfo raster{ VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO };
        raster.polygonMode = VK_POLYGON_MODE_FILL;
        raster.cullMode = VK_CULL_MODE_NONE;
        raster.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
        raster.lineWidth = 1.0f;

        VkPipelineDepthStencilStateCreateInfo depthState{ VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO };
        depthState.depthTestEnable = VK_FALSE;
        depthState.depthWriteEnable = VK_FALSE;

        VkPipelineColorBlendAttachmentState blendAttachment{};
        blendAttachment.blendEnable = VK_TRUE;
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.colorBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
        blendAttachment.alphaBlendOp = VK_BLEND_OP_ADD;
        blendAttachment.colorWriteMask =
            VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
        VkPipelineColorBlendStateCreateInfo blend{ VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO };
        blend.attachmentCount = 1;
        blend.pAttachments = &blendAttachment;

        VkPipelineRenderingCreateInfoKHR overlayRendering{ VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO_KHR };
        const VkFormat overlayColorFormat = vk.swapchainFormat();
        overlayRendering.colorAttachmentCount = 1;
        overlayRendering.pColorAttachmentFormats = &overlayColorFormat;

        VkGraphicsPipelineCreateInfo pipelineInfo{ VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO };
        pipelineInfo.pNext = &overlayRendering;
        pipelineInfo.stageCount = 2;
        pipelineInfo.pStages = stages;
        pipelineInfo.pVertexInputState = &vertexInput;
        pipelineInfo.pInputAssemblyState = &ia;
        pipelineInfo.pViewportState = &vp;
        pipelineInfo.pRasterizationState = &raster;
        pipelineInfo.pMultisampleState = &ms;
        pipelineInfo.pDepthStencilState = &depthState;
        pipelineInfo.pColorBlendState = &blend;
        pipelineInfo.pDynamicState = &dyn;
        pipelineInfo.layout = debugOverlayLayout;
        pipelineInfo.renderPass = VK_NULL_HANDLE;
        vkCheck(vkCreateGraphicsPipelines(dev, VK_NULL_HANDLE, 1, &pipelineInfo, nullptr, &debugOverlayPipeline),
                "vkCreateGraphicsPipelines(debug overlay)");
        vkDestroyShaderModule(dev, vs, nullptr);
        vkDestroyShaderModule(dev, fs, nullptr);
    }

    lastSwapchainGen = vk.swapchainGeneration();
}

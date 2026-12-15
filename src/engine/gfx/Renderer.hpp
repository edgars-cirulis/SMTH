#pragma once
#include <vulkan/vulkan.h>
#include <cstddef>
#include <cstdint>
#include <vector>
#include "../render/DebugOverlay.hpp"
#include "../render/RenderScene.hpp"
#include "VulkanContext.hpp"

#include "Mesh.hpp"
#include "RenderGraph.hpp"
#include "UploadManager.hpp"

#include "../render/ShaderLayouts.hpp"
#include "../voxel/ChunkManager.hpp"
#include "../voxel/VoxelTypes.hpp"

#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <unordered_map>

class Renderer {
   public:
    void init(VulkanContext& vk);
    void shutdown(VulkanContext& vk);

    void drawFrame(VulkanContext& vk, const RenderScene& scene);

    // Gameplay-facing voxel edit API. Edits mark the owning chunk and any
    // boundary neighbours dirty; updated meshes are built asynchronously.
    bool setVoxelBlock(int worldX, int worldY, int worldZ, Engine::Voxel::BlockId block)
    {
        return chunkManager.setBlock(worldX, worldY, worldZ, block);
    }
    Engine::Voxel::BlockId getVoxelBlock(int worldX, int worldY, int worldZ) const { return chunkManager.getBlock(worldX, worldY, worldZ); }

    struct Texture {
        VkImage image{};
        VkDeviceMemory mem{};
        VkImageView view{};
        VkSampler sampler{};
        VkFormat format{};
        uint32_t width = 0, height = 0;
        void destroy(VulkanContext& vk)
        {
            const VkDevice dev = vk.device();
            const VkSampler oldSampler = sampler;
            const VkImageView oldView = view;
            const VkImage oldImage = image;
            const VkDeviceMemory oldMem = mem;

            if (oldSampler || oldView || oldImage || oldMem) {
                vk.deferResourceDeletion([dev, oldSampler, oldView, oldImage, oldMem]() {
                    if (oldSampler)
                        vkDestroySampler(dev, oldSampler, nullptr);
                    if (oldView)
                        vkDestroyImageView(dev, oldView, nullptr);
                    if (oldImage)
                        vkDestroyImage(dev, oldImage, nullptr);
                    if (oldMem)
                        vkFreeMemory(dev, oldMem, nullptr);
                });
            }
            sampler = {};
            view = {};
            image = {};
            mem = {};
        }
    };

   private:
    VkShaderModule makeShader(VulkanContext& vk, const char* path);

    void createPipelines(VulkanContext& vk);
    void destroyPipelines(VulkanContext& vk);

    void createVoxelWorld(VulkanContext& vk);
    bool uploadVoxelChunkMesh(VulkanContext& vk, const Engine::Voxel::ChunkMeshBuildResult& result);
    void updateVoxelChunks(VulkanContext& vk, const glm::vec3& cameraPosition);
    void createShadowResources(VulkanContext& vk);
    void destroyShadowResources(VulkanContext& vk);
    void makeCascadeViewProjections(const RenderScene& scene,
                                    glm::mat4 outMatrices[4],
                                    glm::vec4& outSplits,
                                    glm::vec4& outDepthRanges) const;
    void destroyVoxelWorld(VulkanContext& vk);

    void createFrameResources(VulkanContext& vk);
    void destroyFrameResources(VulkanContext& vk);
    void createMaterialResources(VulkanContext& vk);
    void destroyMaterialResources(VulkanContext& vk);

    void createGtaoResources(VulkanContext& vk);
    void destroyGtaoResources(VulkanContext& vk);
    void createDebugOverlayBuffers(VulkanContext& vk);
    void destroyDebugOverlayBuffers(VulkanContext& vk);

    VkPipelineLayout meshLayout{};
    VkPipeline meshPipeline{};
    VkPipeline depthPrepassPipeline{};
    VkPipeline shadowPipeline{};

    VkPipeline gtaoPipeline{};
    VkPipeline gtaoBlurPipeline{};
    VkPipeline gtaoUpsamplePipeline{};
    VkPipelineLayout gtaoPipelineLayout{};
    VkPipelineLayout gtaoFilterPipelineLayout{};
    VkDescriptorSetLayout gtaoSetLayout{};
    VkDescriptorSetLayout gtaoFilterSetLayout{};
    VkDescriptorPool gtaoPool{};
    VkSampler gtaoDepthSampler{};
    VkSampler gtaoAoSampler{};
    bool gtaoEnabled = false;
    VkPipelineLayout shadowLayout{};

    VkImage shadowImage{};
    VkDeviceMemory shadowMemory{};
    VkImageView shadowLayerViews[4]{};
    VkSampler shadowSampler{};
    static constexpr uint32_t kShadowCascadeCount = 4;
    VkImageLayout shadowImageLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    static constexpr uint32_t kShadowResolution = 2048;

    VkPipelineLayout skyLayout{};
    VkPipeline skyPipeline{};

    VkPipelineLayout debugOverlayLayout{};
    VkPipeline debugOverlayPipeline{};

    UploadManager upload;

    // Each non-empty voxel chunk owns independent device-local vertex/index buffers.
    // Mesh positions are in world space, so all chunk draws use transform slot 0 (identity).
    struct GpuVoxelChunk {
        Engine::Voxel::Int3 coordinate{};
        Mesh mesh;
        glm::vec3 boundsMin{ 0.0f };
        glm::vec3 boundsMax{ 0.0f };
        std::size_t triangleCount = 0;
        std::size_t vertexCount = 0;
        std::size_t indexCount = 0;
        std::uint64_t revisionToken = 0;
    };
    Engine::Voxel::ChunkManager chunkManager;
    std::unordered_map<Engine::Voxel::Int3, std::unique_ptr<GpuVoxelChunk>, Engine::Voxel::Int3Hash> voxelChunks;
    std::size_t voxelTriangleCount = 0;

    struct GpuMaterial {
        Texture baseColor;
        Texture normal;
        Texture metalRough;
        Texture occlusion;
        Texture emissive;
        VkBuffer ubo{};
        VkDeviceMemory uboMem{};
        void* uboMapped = nullptr;
        VkDescriptorSet descriptorSet{};
    };
    Texture whiteAoTexture;
    std::vector<GpuMaterial> gpuMaterials;
    VkDescriptorSetLayout frameSetLayout{};
    VkDescriptorPool framePool{};

    VkDescriptorSetLayout materialSetLayout{};
    VkDescriptorPool materialPool{};

    struct FrameResources {
        VkDescriptorSet frameSet{};
        VkDescriptorSet gtaoSet{};
        VkDescriptorSet gtaoBlurHSet{};
        VkDescriptorSet gtaoBlurVSet{};
        VkDescriptorSet gtaoUpsampleSet{};

        VkBuffer cameraUbo{};
        VkDeviceMemory cameraUboMem{};
        void* cameraUboMapped = nullptr;

        VkBuffer lightUbo{};
        VkDeviceMemory lightUboMem{};
        void* lightUboMapped = nullptr;

        VkBuffer transformSsbo{};
        VkDeviceMemory transformSsboMem{};
        void* transformSsboMapped = nullptr;
    };

    static constexpr uint32_t kFramesInFlight = 2;
    FrameResources frames[kFramesInFlight]{};

    struct DebugOverlayFrameBuffer {
        VkBuffer buffer = VK_NULL_HANDLE;
        VkDeviceMemory memory = VK_NULL_HANDLE;
        void* mapped = nullptr;
    };
    static constexpr std::size_t kDebugOverlayVertexCapacity = 131072;
    DebugOverlayFrameBuffer debugOverlayFrames[kFramesInFlight]{};
    Engine::Render::Debug::Builder debugOverlayBuilder;
    Engine::Voxel::ChunkManagerDebugStats cachedChunkDebugStats{};
    float lastChunkStatsUpdateSeconds = -1000.0f;
    bool debugOverlayOverflowLogged = false;
    std::string gpuDeviceName = "Unknown Vulkan device";

    RenderGraph graph;

    uint64_t lastSwapchainGen = ~0ull;
    double startTimeSeconds = 0.0;
};

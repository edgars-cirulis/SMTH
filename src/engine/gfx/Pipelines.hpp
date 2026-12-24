#pragma once

#include "Resources.hpp"

#include <span>

namespace Engine::Gfx {
class VulkanContext;

enum class Blend {
    None,
    Alpha,
    Additive,
    Premultiplied,
};

struct PipelineDesc {
    const char* vertexShader;
    const char* fragmentShader = nullptr;
    VkPipelineLayout layout;
    std::span<const VkVertexInputBindingDescription> bindings;
    std::span<const VkVertexInputAttributeDescription> attributes;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;
    VkFormat dataFormat = VK_FORMAT_UNDEFINED;
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;
    bool depthTest = false;
    bool depthWrite = true;
    bool depthBias = false;
    Blend blend = Blend::None;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    bool alphaToCoverage = false;
    bool writeData = false;
};

UniquePipeline createPipeline(const VulkanContext& context, const PipelineDesc& desc);
UniquePipelineLayout createLayout(VkDevice device, std::span<const VkDescriptorSetLayout> sets, const VkPushConstantRange& push);

struct PipelineLayouts {
    UniquePipelineLayout sky;
    UniquePipelineLayout voxel;
    UniquePipelineLayout translucent;
    UniquePipelineLayout overlay;
    UniquePipelineLayout outline;
};

PipelineLayouts createPipelineLayouts(VkDevice device,
                                      VkDescriptorSetLayout frameSet,
                                      VkDescriptorSetLayout materialSet,
                                      VkDescriptorSetLayout sceneSet,
                                      VkDescriptorSetLayout interfaceSet);

struct Pipelines {
    UniquePipeline sky;
    UniquePipeline voxelSolid;
    UniquePipeline voxelCutout;
    UniquePipeline water;
    UniquePipeline precipitation;
    UniquePipeline splashes;
    UniquePipeline flames;
    UniquePipeline shadowSolid;
    UniquePipeline shadowCutout;
    UniquePipeline avatar;
    UniquePipeline avatarShadow;
    UniquePipeline overlay;
    UniquePipeline outline;
    UniquePipeline cracks;
};

struct PipelineTargets {
    VkFormat sceneFormat = VK_FORMAT_UNDEFINED;
    VkFormat dataFormat = VK_FORMAT_UNDEFINED;
    VkSampleCountFlagBits sceneSamples = VK_SAMPLE_COUNT_1_BIT;
    VkFormat outputFormat = VK_FORMAT_UNDEFINED;
};

Pipelines createPipelines(const VulkanContext& context, const PipelineLayouts& layouts, const PipelineTargets& targets);
}

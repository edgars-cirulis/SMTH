#pragma once

#include "Resources.hpp"

#include <span>

namespace Engine::Gfx {

class VulkanContext;

enum class Blend {
    None,
    Alpha,     // Source over destination.
    Additive,  // Adds to what is there; used by the bloom.
};

// Where the pipelines differ. Everything else is common to all of them.
struct PipelineDesc {
    const char* vertexShader;
    const char* fragmentShader;
    VkPipelineLayout layout;
    std::span<const VkVertexInputBindingDescription> bindings;  // Empty: no vertex input.
    std::span<const VkVertexInputAttributeDescription> attributes;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;  // Undefined: no colour attachment.
    VkFormat depthFormat = VK_FORMAT_UNDEFINED;  // Undefined: no depth attachment.
    bool depthTest = false;
    bool depthWrite = true;  // Only with depthTest.
    bool depthBias = false;
    Blend blend = Blend::None;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    // The fragment alpha becomes coverage, which smooths cutout edges.
    bool alphaToCoverage = false;
    // False keeps the framebuffer alpha at 1, whatever the shader outputs.
    bool writeAlpha = true;
    // Specialization constant 0 of the fragment shader (PIXELATED_TEXTURES).
    bool pixelatedTextures = false;
};

// Loads shaders/<name>.spv from the working directory and builds the pipeline
// through the context's pipeline cache. Culling is off, viewport and scissor are dynamic.
UniquePipeline createPipeline(const VulkanContext& context, const PipelineDesc& desc);
// One push constant range, any number of descriptor sets.
UniquePipelineLayout createLayout(VkDevice device, std::span<const VkDescriptorSetLayout> sets, const VkPushConstantRange& push);

struct PipelineLayouts {
    UniquePipelineLayout sky;
    UniquePipelineLayout voxel;  // Set 0: frame, set 1: atlas. Used by the mesh, water and shadow pipelines.
    UniquePipelineLayout overlay;
    UniquePipelineLayout outline;
    UniquePipelineLayout distant;  // Set 0: frame, set 1: atlas. The terrain beyond the loaded chunks.
};

PipelineLayouts createPipelineLayouts(VkDevice device, VkDescriptorSetLayout frameSet, VkDescriptorSetLayout atlasSet);

struct Pipelines {
    UniquePipeline sky;
    UniquePipeline voxel;
    UniquePipeline water;  // Translucent water faces; drawn after the voxels.
    UniquePipeline shadow;
    UniquePipeline overlay;
    UniquePipeline outline;
    UniquePipeline distant;  // The terrain beyond the loaded chunks.
};

// What the pipelines draw into.
struct PipelineTargets {
    VkFormat sceneFormat = VK_FORMAT_UNDEFINED;  // The HDR target of the scene pass.
    VkSampleCountFlagBits sceneSamples = VK_SAMPLE_COUNT_1_BIT;
    VkFormat outputFormat = VK_FORMAT_UNDEFINED;  // The swapchain, which the overlay is drawn into.
};

// Loads shaders/*.spv from the working directory. The sky, voxel, water and outline
// pipelines render into the scene target together with the depth buffer; the shadow
// pipeline renders depth only; the overlay renders into the output.
Pipelines createPipelines(const VulkanContext& context,
                          const PipelineLayouts& layouts,
                          const PipelineTargets& targets,
                          bool pixelatedTextures);

}  // namespace Engine::Gfx

#pragma once

#include "Resources.hpp"

namespace Engine::Gfx {

struct PipelineLayouts {
    UniquePipelineLayout sky;
    UniquePipelineLayout voxel;  // Set 0: frame, set 1: atlas. Used by the mesh and shadow pipelines.
    UniquePipelineLayout overlay;
    UniquePipelineLayout outline;
};

PipelineLayouts createPipelineLayouts(VkDevice device, VkDescriptorSetLayout frameSet, VkDescriptorSetLayout atlasSet);

struct Pipelines {
    UniquePipeline sky;
    UniquePipeline voxel;
    UniquePipeline water;  // Translucent water faces; drawn after the voxels.
    UniquePipeline shadow;
    UniquePipeline overlay;
    UniquePipeline outline;
};

// Loads shaders/*.spv from the working directory. All but the shadow
// pipeline render into colorFormat together with the depth buffer, with
// `samples` samples per pixel.
Pipelines createPipelines(VkDevice device, const PipelineLayouts& layouts, VkFormat colorFormat, VkSampleCountFlagBits samples);

}  // namespace Engine::Gfx

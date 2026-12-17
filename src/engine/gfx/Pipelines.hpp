#pragma once

#include "Resources.hpp"

namespace Engine::Gfx {

struct PipelineLayouts {
    UniquePipelineLayout sky;
    UniquePipelineLayout voxel;  // Set 0: frame, set 1: atlas. Used by the mesh and shadow pipelines.
    UniquePipelineLayout overlay;
};

PipelineLayouts createPipelineLayouts(VkDevice device, VkDescriptorSetLayout frameSet, VkDescriptorSetLayout atlasSet);

struct Pipelines {
    UniquePipeline sky;
    UniquePipeline voxel;
    UniquePipeline shadow;
    UniquePipeline overlay;
};

// Loads shaders/*.spv from the working directory. The sky, voxel and overlay
// pipelines all render into colorFormat together with the depth buffer.
Pipelines createPipelines(VkDevice device, const PipelineLayouts& layouts, VkFormat colorFormat);

}  // namespace Engine::Gfx

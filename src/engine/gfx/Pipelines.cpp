#include "Pipelines.hpp"

#include "VulkanCheck.hpp"
#include "VulkanContext.hpp"
#include "engine/render/DebugText.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "engine/voxel/FarTerrainMesh.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <array>
#include <cstddef>
#include <fstream>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace Engine::Gfx {

namespace {

UniqueShaderModule loadShader(VkDevice device, const char* name)
{
    const std::string path = std::string("shaders/") + name + ".spv";
    std::ifstream file(path, std::ios::binary | std::ios::ate);
    if (!file)
        throw std::runtime_error("Unable to open shader (run the game from its output directory): " + path);

    const auto size = static_cast<std::size_t>(file.tellg());
    if (size == 0 || size % sizeof(std::uint32_t) != 0)
        throw std::runtime_error("Invalid SPIR-V size: " + path);

    std::vector<std::uint32_t> code(size / sizeof(std::uint32_t));
    file.seekg(0);
    file.read(reinterpret_cast<char*>(code.data()), static_cast<std::streamsize>(size));
    if (!file)
        throw std::runtime_error("Unable to read shader: " + path);

    const VkShaderModuleCreateInfo info{ .sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO, .codeSize = size, .pCode = code.data() };
    VkShaderModule module{};
    vkCheck(vkCreateShaderModule(device, &info, nullptr, &module), "vkCreateShaderModule");
    return { device, module };
}

}  // namespace

UniquePipeline createPipeline(const VulkanContext& context, const PipelineDesc& desc)
{
    const VkDevice device = context.device();
    const UniqueShaderModule vertex = loadShader(device, desc.vertexShader);
    const UniqueShaderModule fragment = loadShader(device, desc.fragmentShader);
    // Shaders that do not declare the constant ignore it.
    const VkBool32 pixelated = desc.pixelatedTextures ? VK_TRUE : VK_FALSE;
    const VkSpecializationMapEntry pixelatedEntry{ .constantID = 0, .offset = 0, .size = sizeof(VkBool32) };
    const VkSpecializationInfo specialization{
        .mapEntryCount = 1, .pMapEntries = &pixelatedEntry, .dataSize = sizeof(pixelated), .pData = &pixelated
    };
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{ {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT,
          .module = vertex.get(),
          .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = fragment.get(),
          .pName = "main",
          .pSpecializationInfo = &specialization },
    } };

    const VkPipelineVertexInputStateCreateInfo vertexInput{ .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
                                                            .vertexBindingDescriptionCount =
                                                                static_cast<std::uint32_t>(desc.bindings.size()),
                                                            .pVertexBindingDescriptions = desc.bindings.data(),
                                                            .vertexAttributeDescriptionCount =
                                                                static_cast<std::uint32_t>(desc.attributes.size()),
                                                            .pVertexAttributeDescriptions = desc.attributes.data() };
    const VkPipelineInputAssemblyStateCreateInfo inputAssembly{ .sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO,
                                                                .topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST };
    const VkPipelineViewportStateCreateInfo viewport{ .sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO,
                                                      .viewportCount = 1,
                                                      .scissorCount = 1 };
    // No face culling: cutout blocks are visible from both sides. The shadow
    // caster bias works together with the receiver bias in mesh.frag.
    const VkPipelineRasterizationStateCreateInfo rasterization{ .sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO,
                                                                .polygonMode = VK_POLYGON_MODE_FILL,
                                                                .cullMode = VK_CULL_MODE_NONE,
                                                                .frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE,
                                                                .depthBiasEnable = desc.depthBias ? VK_TRUE : VK_FALSE,
                                                                .depthBiasConstantFactor = 1.0f,
                                                                .depthBiasSlopeFactor = 1.5f,
                                                                .lineWidth = 1.0f };
    const VkPipelineMultisampleStateCreateInfo multisample{ .sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO,
                                                            .rasterizationSamples = desc.samples,
                                                            .alphaToCoverageEnable = desc.alphaToCoverage ? VK_TRUE : VK_FALSE };
    const VkPipelineDepthStencilStateCreateInfo depthStencil{ .sType = VK_STRUCTURE_TYPE_PIPELINE_DEPTH_STENCIL_STATE_CREATE_INFO,
                                                              .depthTestEnable = desc.depthTest ? VK_TRUE : VK_FALSE,
                                                              .depthWriteEnable = desc.depthTest && desc.depthWrite ? VK_TRUE : VK_FALSE,
                                                              .depthCompareOp = VK_COMPARE_OP_LESS_OR_EQUAL };

    VkColorComponentFlags writeMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT;
    if (desc.writeAlpha)
        writeMask |= VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendAttachmentState blendAttachment{ .blendEnable = desc.blend != Blend::None ? VK_TRUE : VK_FALSE,
                                                         .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                                                         .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                         .colorBlendOp = VK_BLEND_OP_ADD,
                                                         .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                                                         .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                         .alphaBlendOp = VK_BLEND_OP_ADD,
                                                         .colorWriteMask = writeMask };
    if (desc.blend == Blend::Additive) {
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
    const std::uint32_t colorCount = desc.colorFormat != VK_FORMAT_UNDEFINED ? 1u : 0u;
    const VkPipelineColorBlendStateCreateInfo colorBlend{ .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                                          .attachmentCount = colorCount,
                                                          .pAttachments = &blendAttachment };

    constexpr std::array<VkDynamicState, 2> dynamicStates{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    const VkPipelineDynamicStateCreateInfo dynamic{ .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                                                    .dynamicStateCount = dynamicStates.size(),
                                                    .pDynamicStates = dynamicStates.data() };
    const VkPipelineRenderingCreateInfo rendering{ .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                                                   .colorAttachmentCount = colorCount,
                                                   .pColorAttachmentFormats = &desc.colorFormat,
                                                   .depthAttachmentFormat = desc.depthFormat };

    const VkGraphicsPipelineCreateInfo info{ .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                             .pNext = &rendering,
                                             .stageCount = stages.size(),
                                             .pStages = stages.data(),
                                             .pVertexInputState = &vertexInput,
                                             .pInputAssemblyState = &inputAssembly,
                                             .pViewportState = &viewport,
                                             .pRasterizationState = &rasterization,
                                             .pMultisampleState = &multisample,
                                             .pDepthStencilState = &depthStencil,
                                             .pColorBlendState = &colorBlend,
                                             .pDynamicState = &dynamic,
                                             .layout = desc.layout };
    VkPipeline pipeline{};
    vkCheck(vkCreateGraphicsPipelines(device, context.pipelineCache(), 1, &info, nullptr, &pipeline), desc.vertexShader);
    context.name(pipeline, desc.vertexShader);
    return { device, pipeline };
}

UniquePipelineLayout createLayout(VkDevice device, std::span<const VkDescriptorSetLayout> sets, const VkPushConstantRange& push)
{
    const VkPipelineLayoutCreateInfo info{ .sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO,
                                           .setLayoutCount = static_cast<std::uint32_t>(sets.size()),
                                           .pSetLayouts = sets.data(),
                                           .pushConstantRangeCount = 1,
                                           .pPushConstantRanges = &push };
    VkPipelineLayout layout{};
    vkCheck(vkCreatePipelineLayout(device, &info, nullptr, &layout), "vkCreatePipelineLayout");
    return { device, layout };
}

PipelineLayouts createPipelineLayouts(VkDevice device, VkDescriptorSetLayout frameSet, VkDescriptorSetLayout atlasSet)
{
    const std::array<VkDescriptorSetLayout, 2> voxelSets{ frameSet, atlasSet };
    return {
        .sky = createLayout(device, {}, { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::SkyPush) }),
        .voxel = createLayout(device, voxelSets, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::VoxelPush) }),
        .overlay = createLayout(device, {}, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::OverlayPush) }),
        .outline = createLayout(device, {}, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::OutlinePush) }),
        .distant =
            createLayout(device, voxelSets, { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::FarPush) }),
    };
}

Pipelines createPipelines(const VulkanContext& context,
                          const PipelineLayouts& layouts,
                          const PipelineTargets& targets,
                          bool pixelatedTextures)
{
    // Voxel meshes: one packed vertex per vertex, and the offset of the chunk per draw.
    const std::array<VkVertexInputBindingDescription, 2> voxelBindings{ {
        { 0, sizeof(Voxel::PackedVoxelVertex), VK_VERTEX_INPUT_RATE_VERTEX },
        { 1, sizeof(glm::vec4), VK_VERTEX_INPUT_RATE_INSTANCE },
    } };
    const std::array<VkVertexInputAttributeDescription, 2> voxelAttributes{ {
        { 0, 0, VK_FORMAT_R32G32_UINT, 0 },
        { 1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
    } };
    const std::array<VkVertexInputBindingDescription, 1> overlayBindings{ { { 0, sizeof(Render::OverlayVertex),
                                                                              VK_VERTEX_INPUT_RATE_VERTEX } } };
    const std::array<VkVertexInputAttributeDescription, 2> overlayAttributes{ {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Render::OverlayVertex, x) },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::OverlayVertex, color) },
    } };
    const std::array<VkVertexInputBindingDescription, 1> distantBindings{ { { 0, sizeof(Voxel::FarTerrainVertex),
                                                                              VK_VERTEX_INPUT_RATE_VERTEX } } };
    const std::array<VkVertexInputAttributeDescription, 3> distantAttributes{ {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(Voxel::FarTerrainVertex, x) },
        { 1, 0, VK_FORMAT_R8G8B8A8_UNORM, offsetof(Voxel::FarTerrainVertex, color) },
        { 2, 0, VK_FORMAT_R16G16_SNORM, offsetof(Voxel::FarTerrainVertex, normalX) },
    } };
    const VkFormat scene = targets.sceneFormat;
    const VkSampleCountFlagBits samples = targets.sceneSamples;

    return {
        .sky = createPipeline(context, { .vertexShader = "sky.vert",
                                         .fragmentShader = "sky.frag",
                                         .layout = layouts.sky.get(),
                                         .colorFormat = scene,
                                         .depthFormat = kDepthFormat,
                                         .samples = samples }),
        .voxel = createPipeline(context, { .vertexShader = "mesh.vert",
                                           .fragmentShader = "mesh.frag",
                                           .layout = layouts.voxel.get(),
                                           .bindings = voxelBindings,
                                           .attributes = voxelAttributes,
                                           .colorFormat = scene,
                                           .depthFormat = kDepthFormat,
                                           .depthTest = true,
                                           .samples = samples,
                                           .alphaToCoverage = true,
                                           .writeAlpha = false,
                                           .pixelatedTextures = pixelatedTextures }),
        .water = createPipeline(context, { .vertexShader = "water.vert",
                                           .fragmentShader = "water.frag",
                                           .layout = layouts.voxel.get(),
                                           .bindings = voxelBindings,
                                           .attributes = voxelAttributes,
                                           .colorFormat = scene,
                                           .depthFormat = kDepthFormat,
                                           .depthTest = true,
                                           .depthWrite = false,
                                           .blend = Blend::Alpha,
                                           .samples = samples }),
        .shadow = createPipeline(context, { .vertexShader = "shadow.vert",
                                            .fragmentShader = "shadow.frag",
                                            .layout = layouts.voxel.get(),
                                            .bindings = voxelBindings,
                                            .attributes = voxelAttributes,
                                            .depthFormat = kDepthFormat,
                                            .depthTest = true,
                                            .depthBias = true,
                                            .pixelatedTextures = pixelatedTextures }),
        .overlay = createPipeline(context, { .vertexShader = "debug_overlay.vert",
                                             .fragmentShader = "debug_overlay.frag",
                                             .layout = layouts.overlay.get(),
                                             .bindings = overlayBindings,
                                             .attributes = overlayAttributes,
                                             .colorFormat = targets.outputFormat,
                                             .blend = Blend::Alpha }),
        .outline = createPipeline(context, { .vertexShader = "outline.vert",
                                             .fragmentShader = "outline.frag",
                                             .layout = layouts.outline.get(),
                                             .colorFormat = scene,
                                             .depthFormat = kDepthFormat,
                                             .depthTest = true,
                                             .samples = samples }),
        .distant = createPipeline(context, { .vertexShader = "far.vert",
                                             .fragmentShader = "far.frag",
                                             .layout = layouts.distant.get(),
                                             .bindings = distantBindings,
                                             .attributes = distantAttributes,
                                             .colorFormat = scene,
                                             .depthFormat = kDepthFormat,
                                             .depthTest = true,
                                             .samples = samples,
                                             .writeAlpha = false }),
    };
}

}  // namespace Engine::Gfx

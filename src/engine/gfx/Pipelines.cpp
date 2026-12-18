#include "Pipelines.hpp"

#include "VulkanCheck.hpp"
#include "VulkanContext.hpp"
#include "engine/render/DebugText.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "engine/voxel/VoxelTypes.hpp"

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

// Where the pipelines differ. Everything else is common to all of them.
struct PipelineDesc {
    const char* vertexShader;
    const char* fragmentShader;
    VkPipelineLayout layout;
    std::uint32_t vertexStride = 0;  // Zero: no vertex input.
    std::span<const VkVertexInputAttributeDescription> attributes;
    VkFormat colorFormat = VK_FORMAT_UNDEFINED;  // Undefined: depth only.
    bool depthTest = false;
    bool depthWrite = true;  // Only with depthTest.
    bool depthBias = false;
    bool alphaBlend = false;
    VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT;
    // The fragment alpha becomes coverage, which smooths cutout edges.
    bool alphaToCoverage = false;
    // False keeps the framebuffer alpha at 1, whatever the shader outputs.
    bool writeAlpha = true;
};

UniquePipeline createPipeline(VkDevice device, const PipelineDesc& desc)
{
    const UniqueShaderModule vertex = loadShader(device, desc.vertexShader);
    const UniqueShaderModule fragment = loadShader(device, desc.fragmentShader);
    const std::array<VkPipelineShaderStageCreateInfo, 2> stages{ {
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_VERTEX_BIT,
          .module = vertex.get(),
          .pName = "main" },
        { .sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO,
          .stage = VK_SHADER_STAGE_FRAGMENT_BIT,
          .module = fragment.get(),
          .pName = "main" },
    } };

    const VkVertexInputBindingDescription binding{ 0, desc.vertexStride, VK_VERTEX_INPUT_RATE_VERTEX };
    const VkPipelineVertexInputStateCreateInfo vertexInput{ .sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO,
                                                            .vertexBindingDescriptionCount = desc.vertexStride ? 1u : 0u,
                                                            .pVertexBindingDescriptions = &binding,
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
    const VkPipelineColorBlendAttachmentState blendAttachment{ .blendEnable = desc.alphaBlend ? VK_TRUE : VK_FALSE,
                                                               .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                                                               .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                               .colorBlendOp = VK_BLEND_OP_ADD,
                                                               .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                                                               .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                               .alphaBlendOp = VK_BLEND_OP_ADD,
                                                               .colorWriteMask = writeMask };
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
                                                   .depthAttachmentFormat = kDepthFormat };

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
    vkCheck(vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &info, nullptr, &pipeline), desc.vertexShader);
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

}  // namespace

PipelineLayouts createPipelineLayouts(VkDevice device, VkDescriptorSetLayout frameSet, VkDescriptorSetLayout atlasSet)
{
    const std::array<VkDescriptorSetLayout, 2> voxelSets{ frameSet, atlasSet };
    return {
        .sky = createLayout(device, {}, { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::SkyPush) }),
        .voxel = createLayout(device, voxelSets, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::VoxelPush) }),
        .overlay = createLayout(device, {}, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::OverlayPush) }),
        .outline = createLayout(device, {}, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::OutlinePush) }),
    };
}

Pipelines createPipelines(VkDevice device, const PipelineLayouts& layouts, VkFormat colorFormat, VkSampleCountFlagBits samples)
{
    using Voxel::VoxelVertex;
    const std::array<VkVertexInputAttributeDescription, 6> voxelAttributes{ {
        { 0, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(VoxelVertex, position) },
        { 1, 0, VK_FORMAT_R32G32B32_SFLOAT, offsetof(VoxelVertex, normal) },
        { 2, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(VoxelVertex, uv) },
        { 3, 0, VK_FORMAT_R32_UINT, offsetof(VoxelVertex, textureTile) },
        { 4, 0, VK_FORMAT_R32_SFLOAT, offsetof(VoxelVertex, ambientOcclusion) },
        // Sky light and block light, two bytes read as 0..1.
        { 5, 0, VK_FORMAT_R8G8_UNORM, offsetof(VoxelVertex, skyLight) },
    } };
    static_assert(offsetof(Voxel::VoxelVertex, blockLight) == offsetof(Voxel::VoxelVertex, skyLight) + 1);
    // Water needs the position, the normal and the light.
    const std::array<VkVertexInputAttributeDescription, 3> waterAttributes{ voxelAttributes[0], voxelAttributes[1], voxelAttributes[5] };
    // The shadow shader needs the tile as well as the UV to cut out leaf holes.
    const std::array<VkVertexInputAttributeDescription, 3> shadowAttributes{ voxelAttributes[0], voxelAttributes[2], voxelAttributes[3] };
    const std::array<VkVertexInputAttributeDescription, 2> overlayAttributes{ {
        { 0, 0, VK_FORMAT_R32G32_SFLOAT, offsetof(Render::OverlayVertex, x) },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::OverlayVertex, color) },
    } };

    return {
        .sky = createPipeline(device, { .vertexShader = "sky.vert",
                                        .fragmentShader = "sky.frag",
                                        .layout = layouts.sky.get(),
                                        .colorFormat = colorFormat,
                                        .samples = samples }),
        .voxel = createPipeline(device, { .vertexShader = "mesh.vert",
                                          .fragmentShader = "mesh.frag",
                                          .layout = layouts.voxel.get(),
                                          .vertexStride = sizeof(VoxelVertex),
                                          .attributes = voxelAttributes,
                                          .colorFormat = colorFormat,
                                          .depthTest = true,
                                          .samples = samples,
                                          .alphaToCoverage = true,
                                          .writeAlpha = false }),
        .water = createPipeline(device, { .vertexShader = "water.vert",
                                          .fragmentShader = "water.frag",
                                          .layout = layouts.voxel.get(),
                                          .vertexStride = sizeof(VoxelVertex),
                                          .attributes = waterAttributes,
                                          .colorFormat = colorFormat,
                                          .depthTest = true,
                                          .depthWrite = false,
                                          .alphaBlend = true,
                                          .samples = samples }),
        .shadow = createPipeline(device, { .vertexShader = "shadow.vert",
                                           .fragmentShader = "shadow.frag",
                                           .layout = layouts.voxel.get(),
                                           .vertexStride = sizeof(VoxelVertex),
                                           .attributes = shadowAttributes,
                                           .depthTest = true,
                                           .depthBias = true }),
        .overlay = createPipeline(device, { .vertexShader = "debug_overlay.vert",
                                            .fragmentShader = "debug_overlay.frag",
                                            .layout = layouts.overlay.get(),
                                            .vertexStride = sizeof(Render::OverlayVertex),
                                            .attributes = overlayAttributes,
                                            .colorFormat = colorFormat,
                                            .alphaBlend = true,
                                            .samples = samples }),
        .outline = createPipeline(device, { .vertexShader = "outline.vert",
                                            .fragmentShader = "outline.frag",
                                            .layout = layouts.outline.get(),
                                            .colorFormat = colorFormat,
                                            .depthTest = true,
                                            .samples = samples }),
    };
}

}  // namespace Engine::Gfx

#include "Pipelines.hpp"

#include "VulkanCheck.hpp"
#include "VulkanContext.hpp"
#include "engine/render/DebugText.hpp"
#include "engine/render/Lamps.hpp"
#include "engine/render/ShaderInterface.hpp"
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
}

UniquePipeline createPipeline(const VulkanContext& context, const PipelineDesc& desc)
{
    const VkDevice device = context.device();
    const UniqueShaderModule vertex = loadShader(device, desc.vertexShader);
    UniqueShaderModule fragment;
    if (desc.fragmentShader)
        fragment = loadShader(device, desc.fragmentShader);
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

    constexpr VkColorComponentFlags kAllChannels =
        VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendAttachmentState blendAttachment{ .blendEnable = desc.blend != Blend::None ? VK_TRUE : VK_FALSE,
                                                         .srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA,
                                                         .dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                         .colorBlendOp = VK_BLEND_OP_ADD,
                                                         .srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE,
                                                         .dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA,
                                                         .alphaBlendOp = VK_BLEND_OP_ADD,
                                                         .colorWriteMask = kAllChannels };
    if (desc.blend == Blend::Premultiplied)
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
    if (desc.blend == Blend::Additive) {
        blendAttachment.srcColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
        blendAttachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    }
    const std::array<VkFormat, 2> colorFormats{ desc.colorFormat, desc.dataFormat };
    VkPipelineColorBlendAttachmentState dataAttachment{ .blendEnable = VK_FALSE,
                                                        .colorWriteMask = desc.writeData ? kAllChannels : VkColorComponentFlags{ 0 } };
    const std::array<VkPipelineColorBlendAttachmentState, 2> blendAttachments{ blendAttachment, dataAttachment };
    const std::uint32_t colorCount = desc.colorFormat != VK_FORMAT_UNDEFINED ? (desc.dataFormat != VK_FORMAT_UNDEFINED ? 2u : 1u) : 0u;
    const VkPipelineColorBlendStateCreateInfo colorBlend{ .sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO,
                                                          .attachmentCount = colorCount,
                                                          .pAttachments = blendAttachments.data() };

    constexpr std::array<VkDynamicState, 2> dynamicStates{ VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    const VkPipelineDynamicStateCreateInfo dynamic{ .sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO,
                                                    .dynamicStateCount = static_cast<uint32_t>(dynamicStates.size()),
                                                    .pDynamicStates = dynamicStates.data() };
    const VkPipelineRenderingCreateInfo rendering{ .sType = VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO,
                                                   .colorAttachmentCount = colorCount,
                                                   .pColorAttachmentFormats = colorFormats.data(),
                                                   .depthAttachmentFormat = desc.depthFormat };

    const VkGraphicsPipelineCreateInfo info{ .sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO,
                                             .pNext = &rendering,
                                             .stageCount = desc.fragmentShader ? 2u : 1u,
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
                                           .pushConstantRangeCount = push.size > 0 ? 1u : 0u,
                                           .pPushConstantRanges = &push };
    VkPipelineLayout layout{};
    vkCheck(vkCreatePipelineLayout(device, &info, nullptr, &layout), "vkCreatePipelineLayout");
    return { device, layout };
}

PipelineLayouts createPipelineLayouts(VkDevice device,
                                      VkDescriptorSetLayout frameSet,
                                      VkDescriptorSetLayout materialSet,
                                      VkDescriptorSetLayout sceneSet,
                                      VkDescriptorSetLayout interfaceSet)
{
    const std::array<VkDescriptorSetLayout, 2> voxelSets{ frameSet, materialSet };
    const std::array<VkDescriptorSetLayout, 2> skySets{ frameSet, sceneSet };
    const std::array<VkDescriptorSetLayout, 3> translucentSets{ frameSet, materialSet, sceneSet };
    return {
        .sky = createLayout(device, skySets, { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::SkyPush) }),
        .voxel = createLayout(device, voxelSets, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::VoxelPush) }),
        .translucent = createLayout(device, translucentSets, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::VoxelPush) }),
        .overlay = createLayout(device, { &interfaceSet, 1 },
                                { VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Render::OverlayPush) }),
        .outline = createLayout(device, {}, { VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Render::OutlinePush) }),
    };
}

Pipelines createPipelines(const VulkanContext& context, const PipelineLayouts& layouts, const PipelineTargets& targets)
{
    const std::array<VkVertexInputBindingDescription, 2> voxelBindings{ {
        { 0, sizeof(Voxel::PackedVoxelVertex), VK_VERTEX_INPUT_RATE_VERTEX },
        { 1, sizeof(glm::vec4), VK_VERTEX_INPUT_RATE_INSTANCE },
    } };
    const std::array<VkVertexInputAttributeDescription, 2> voxelAttributes{ {
        { 0, 0, VK_FORMAT_R32G32_UINT, 0 },
        { 1, 1, VK_FORMAT_R32G32B32A32_SFLOAT, 0 },
    } };
    const std::array<VkVertexInputBindingDescription, 1> avatarBindings{ { { 0, sizeof(Render::AvatarInstance),
                                                                             VK_VERTEX_INPUT_RATE_INSTANCE } } };
    const std::array<VkVertexInputAttributeDescription, 5> avatarAttributes{ {
        { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::AvatarInstance, rotation) },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::AvatarInstance, position) },
        { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::AvatarInstance, size) },
        { 3, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::AvatarInstance, base) },
        { 4, 0, VK_FORMAT_R32G32B32A32_UINT, offsetof(Render::AvatarInstance, tilesLow) },
    } };
    const std::array<VkVertexInputAttributeDescription, 4> avatarShadowAttributes{ {
        avatarAttributes[0],
        avatarAttributes[1],
        avatarAttributes[2],
        { 3, 0, VK_FORMAT_R32G32B32A32_UINT, offsetof(Render::AvatarInstance, tilesLow) },
    } };
    const std::array<VkVertexInputBindingDescription, 1> overlayBindings{ { { 0, sizeof(Render::OverlayVertex),
                                                                              VK_VERTEX_INPUT_RATE_VERTEX } } };
    const std::array<VkVertexInputAttributeDescription, 3> overlayAttributes{ {
        { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::OverlayVertex, x) },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::OverlayVertex, color) },
        { 2, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::OverlayVertex, shape) },
    } };
    const VkFormat scene = targets.sceneFormat;
    const VkFormat data = targets.dataFormat;
    const VkSampleCountFlagBits samples = targets.sceneSamples;

    const std::array<VkVertexInputBindingDescription, 1> flameBindings{ { { 0, sizeof(Render::FlameInstance),
                                                                            VK_VERTEX_INPUT_RATE_INSTANCE } } };
    const std::array<VkVertexInputAttributeDescription, 2> flameAttributes{ {
        { 0, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::FlameInstance, spot) },
        { 1, 0, VK_FORMAT_R32G32B32A32_SFLOAT, offsetof(Render::FlameInstance, look) },
    } };
    const auto translucent = [&](const char* vertex, const char* fragment, Blend blend) {
        return createPipeline(context, { .vertexShader = vertex,
                                         .fragmentShader = fragment,
                                         .layout = layouts.translucent.get(),
                                         .colorFormat = scene,
                                         .depthFormat = kDepthFormat,
                                         .depthTest = true,
                                         .depthWrite = false,
                                         .blend = blend });
    };

    return {
        .sky = createPipeline(context, { .vertexShader = "sky.vert",
                                         .fragmentShader = "sky.frag",
                                         .layout = layouts.sky.get(),
                                         .colorFormat = scene,
                                         .depthFormat = kDepthFormat,
                                         .depthTest = true,
                                         .depthWrite = false,
                                         .samples = samples }),
        .voxelSolid = createPipeline(context, { .vertexShader = "mesh.vert",
                                                .fragmentShader = "mesh_solid.frag",
                                                .layout = layouts.voxel.get(),
                                                .bindings = voxelBindings,
                                                .attributes = voxelAttributes,
                                                .colorFormat = scene,
                                                .dataFormat = data,
                                                .depthFormat = kDepthFormat,
                                                .depthTest = true,
                                                .samples = samples,
                                                .writeData = true }),
        .voxelCutout = createPipeline(context, { .vertexShader = "mesh.vert",
                                                 .fragmentShader = "mesh_cutout.frag",
                                                 .layout = layouts.voxel.get(),
                                                 .bindings = voxelBindings,
                                                 .attributes = voxelAttributes,
                                                 .colorFormat = scene,
                                                 .dataFormat = data,
                                                 .depthFormat = kDepthFormat,
                                                 .depthTest = true,
                                                 .samples = samples,
                                                 .alphaToCoverage = true,
                                                 .writeData = true }),
        .water = createPipeline(context, { .vertexShader = "water.vert",
                                           .fragmentShader = "water.frag",
                                           .layout = layouts.translucent.get(),
                                           .bindings = voxelBindings,
                                           .attributes = voxelAttributes,
                                           .colorFormat = scene,
                                           .depthFormat = kDepthFormat,
                                           .depthTest = true }),
        .precipitation = translucent("precip.vert", "precip.frag", Blend::Alpha),
        .splashes = translucent("splash.vert", "splash.frag", Blend::Alpha),
        .flames = createPipeline(context, { .vertexShader = "flame.vert",
                                            .fragmentShader = "flame.frag",
                                            .layout = layouts.translucent.get(),
                                            .bindings = flameBindings,
                                            .attributes = flameAttributes,
                                            .colorFormat = scene,
                                            .depthFormat = kDepthFormat,
                                            .depthTest = true,
                                            .depthWrite = false,
                                            .blend = Blend::Premultiplied }),
        .shadowSolid = createPipeline(context, { .vertexShader = "shadow_solid.vert",
                                                 .layout = layouts.voxel.get(),
                                                 .bindings = voxelBindings,
                                                 .attributes = voxelAttributes,
                                                 .depthFormat = kDepthFormat,
                                                 .depthTest = true,
                                                 .depthBias = true }),
        .shadowCutout = createPipeline(context, { .vertexShader = "shadow.vert",
                                                  .fragmentShader = "shadow.frag",
                                                  .layout = layouts.voxel.get(),
                                                  .bindings = voxelBindings,
                                                  .attributes = voxelAttributes,
                                                  .depthFormat = kDepthFormat,
                                                  .depthTest = true,
                                                  .depthBias = true }),
        .avatar = createPipeline(context, { .vertexShader = "avatar.vert",
                                            .fragmentShader = "avatar.frag",
                                            .layout = layouts.voxel.get(),
                                            .bindings = avatarBindings,
                                            .attributes = avatarAttributes,
                                            .colorFormat = scene,
                                            .dataFormat = data,
                                            .depthFormat = kDepthFormat,
                                            .depthTest = true,
                                            .samples = samples,
                                            .writeData = true }),
        .avatarShadow = createPipeline(context, { .vertexShader = "avatar_shadow.vert",
                                                  .layout = layouts.voxel.get(),
                                                  .bindings = avatarBindings,
                                                  .attributes = avatarShadowAttributes,
                                                  .depthFormat = kDepthFormat,
                                                  .depthTest = true,
                                                  .depthBias = true }),
        .overlay = createPipeline(context, { .vertexShader = "interface.vert",
                                             .fragmentShader = "interface.frag",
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
                                             .depthWrite = false,
                                             .blend = Blend::Alpha }),
        .cracks = createPipeline(context, { .vertexShader = "crack.vert",
                                            .fragmentShader = "crack.frag",
                                            .layout = layouts.outline.get(),
                                            .colorFormat = scene,
                                            .depthFormat = kDepthFormat,
                                            .depthTest = true,
                                            .depthWrite = false,
                                            .blend = Blend::Alpha }),
    };
}
}

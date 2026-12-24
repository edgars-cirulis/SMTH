#include "MaterialLibrary.hpp"

#include "Commands.hpp"
#include "Pipelines.hpp"
#include "VulkanCheck.hpp"
#include "engine/render/MaterialPacking.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <span>
#include <stdexcept>
#include <string>
#include <vector>

namespace Engine::Gfx {
namespace {
constexpr VkFormat kColorFormat = VK_FORMAT_R8G8B8A8_SRGB;
constexpr VkFormat kFinishFormat = VK_FORMAT_R8G8B8A8_UNORM;
constexpr std::uint32_t kFaceSize = 128;
constexpr std::uint32_t kFaceMips = std::bit_width(kFaceSize);
constexpr std::uint32_t kFacesPerMaterial = 2;
constexpr std::uint32_t kLayers = Voxel::kBlockTileCount * kFacesPerMaterial;
constexpr std::uint32_t kSheetColumns = 16;
constexpr VkExtent2D kSheetSize{ kSheetColumns * kFaceSize, (kLayers + kSheetColumns - 1) / kSheetColumns * kFaceSize };
constexpr std::uint32_t kDetailSize = 512;
constexpr std::uint32_t kDetailColumns = 4;
constexpr std::uint32_t kDetailLayers = 13;
constexpr VkExtent2D kDetailSheet{ kDetailColumns * kDetailSize, (kDetailLayers + kDetailColumns - 1) / kDetailColumns * kDetailSize };
constexpr float kColorAnisotropy = 8.0f;
constexpr float kFinishAnisotropy = 2.0f;

struct Sheet {
    std::uint32_t face;
    std::uint32_t columns;
    std::uint32_t layers;

    std::uint32_t mips() const { return static_cast<std::uint32_t>(std::bit_width(face)); }
};
constexpr Sheet kSurfaceSheet{ kFaceSize, kSheetColumns, kLayers };
constexpr Sheet kDetailSheetLayout{ kDetailSize, kDetailColumns, kDetailLayers };

void copySheetToLayers(VkCommandBuffer cmd, VkImage sheet, VkImage layers, const Sheet& layout)
{
    std::vector<VkImageCopy> regions;
    regions.reserve(layout.layers);
    for (std::uint32_t layer = 0; layer < layout.layers; ++layer)
        regions.push_back({ .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 },
                            .srcOffset = { static_cast<std::int32_t>(layer % layout.columns * layout.face),
                                           static_cast<std::int32_t>(layer / layout.columns * layout.face), 0 },
                            .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, layer, 1 },
                            .extent = { layout.face, layout.face, 1 } });
    vkCmdCopyImage(cmd, sheet, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, layers, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                   static_cast<std::uint32_t>(regions.size()), regions.data());
}

void buildMips(const VulkanContext& context, VkCommandBuffer cmd, VkImage image, const Sheet& layout)
{
    const auto level = [&layout](std::uint32_t mip) {
        return VkImageSubresourceRange{ VK_IMAGE_ASPECT_COLOR_BIT, mip, 1, 0, layout.layers };
    };
    for (std::uint32_t mip = 1; mip < layout.mips(); ++mip) {
        const VkImageMemoryBarrier2 ready = transition(image, kAsCopyTarget, kAsCopySource, level(mip - 1));
        context.barrier(cmd, { &ready, 1 });
        const auto from = static_cast<std::int32_t>(layout.face >> (mip - 1));
        const auto to = static_cast<std::int32_t>(layout.face >> mip);
        const VkImageBlit blit{ .srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, mip - 1, 0, layout.layers },
                                .srcOffsets = { { 0, 0, 0 }, { from, from, 1 } },
                                .dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, mip, 0, layout.layers },
                                .dstOffsets = { { 0, 0, 0 }, { to, to, 1 } } };
        vkCmdBlitImage(cmd, image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &blit,
                       VK_FILTER_LINEAR);
    }
    const std::array<VkImageMemoryBarrier2, 2> finished{
        transition(image, kAsCopySource, kAsTexture, { VK_IMAGE_ASPECT_COLOR_BIT, 0, layout.mips() - 1, 0, layout.layers }),
        transition(image, kAsCopyTarget, kAsTexture, level(layout.mips() - 1)),
    };
    context.barrier(cmd, finished);
}
}

MaterialLibrary::MaterialLibrary(VulkanContext& context, Uploader& uploader) : context(context)
{
    if (context.limits().maxImageArrayLayers < kLayers)
        throw std::runtime_error("This graphics card cannot hold the block surfaces (it needs " + std::to_string(kLayers) +
                                 " image layers)");
    createLayout();
    uploadTable(uploader);
    bakeSurfaces(uploader);
    bakeDetails(uploader);
    writeTextures();
}

void MaterialLibrary::createLayout()
{
    const std::array<VkDescriptorSetLayoutBinding, 4> bindings{ {
        { 0, VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 1, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 2, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
        { 3, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr },
    } };
    layout = createDescriptorSetLayout(context.device(), bindings);
    const std::array<VkDescriptorPoolSize, 2> sizes{ {
        { VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 1 },
        { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 3 },
    } };
    pool = createDescriptorPool(context.device(), 1, sizes);
    descriptor = allocateDescriptorSet(context.device(), pool.get(), layout.get());
}

void MaterialLibrary::uploadTable(Uploader& uploader)
{
    const Render::MaterialBlock block = Render::packMaterials();
    table = Buffer(context.deviceRef(), sizeof(block), VK_BUFFER_USAGE_STORAGE_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                   VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    context.name(table.handle(), "block material table");
    uploader.toBuffer(table.handle(), 0, std::as_bytes(std::span(&block, 1)));
    uploader.submit();

    const VkDescriptorBufferInfo info{ table.handle(), 0, sizeof(block) };
    const VkWriteDescriptorSet write{ .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                                      .dstSet = descriptor,
                                      .dstBinding = 0,
                                      .descriptorCount = 1,
                                      .descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER,
                                      .pBufferInfo = &info };
    vkUpdateDescriptorSets(context.device(), 1, &write, 0, nullptr);
}

void MaterialLibrary::bakeSurfaces(Uploader& uploader)
{
    constexpr VkImageUsageFlags kSheetUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    constexpr VkImageUsageFlags kLayerUsage =
        VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    const auto makeLayers = [&](VkFormat format, const char* name) {
        Image image(context.deviceRef(),
                    imageInfo({ kFaceSize, kFaceSize }, format, kLayerUsage, VK_SAMPLE_COUNT_1_BIT, kFaceMips, kLayers),
                    VK_IMAGE_ASPECT_COLOR_BIT);
        context.name(image.handle(), name);
        return image;
    };
    const Image colorSheet(context.deviceRef(), imageInfo(kSheetSize, kColorFormat, kSheetUsage), VK_IMAGE_ASPECT_COLOR_BIT);
    const Image finishSheet(context.deviceRef(), imageInfo(kSheetSize, kFinishFormat, kSheetUsage), VK_IMAGE_ASPECT_COLOR_BIT);
    colors = makeLayers(kColorFormat, "block surface colours");
    finishes = makeLayers(kFinishFormat, "block surface finishes");

    const VkDescriptorSetLayout setLayoutHandle = layout.get();
    const std::array<VkDescriptorSetLayout, 2> sets{ setLayoutHandle, setLayoutHandle };
    const UniquePipelineLayout pipelineLayout =
        Gfx::createLayout(context.device(), sets, { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(std::uint32_t) });
    const UniquePipeline pipeline = createPipeline(context, { .vertexShader = "fullscreen.vert",
                                                              .fragmentShader = "material_bake.frag",
                                                              .layout = pipelineLayout.get(),
                                                              .colorFormat = kColorFormat,
                                                              .dataFormat = kFinishFormat,
                                                              .writeData = true });

    const VkCommandBuffer cmd = uploader.commands();
    const std::array<VkImageMemoryBarrier2, 2> begin{ transition(colorSheet.handle(), {}, kAsColorTarget),
                                                      transition(finishSheet.handle(), {}, kAsColorTarget) };
    context.barrier(cmd, begin);
    const std::array<VkRenderingAttachmentInfo, 2> attachments{ colorAttachment(colorSheet.view(), VK_ATTACHMENT_LOAD_OP_CLEAR),
                                                                colorAttachment(finishSheet.view(), VK_ATTACHMENT_LOAD_OP_CLEAR) };
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, kSheetSize },
                                     .layerCount = 1,
                                     .colorAttachmentCount = static_cast<std::uint32_t>(attachments.size()),
                                     .pColorAttachments = attachments.data() };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, kSheetSize);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.get());
    vkCmdBindDescriptorSets(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipelineLayout.get(), 1, 1, &descriptor, 0, nullptr);
    vkCmdPushConstants(cmd, pipelineLayout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(kSheetColumns), &kSheetColumns);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endRendering(cmd);

    const std::array<VkImageMemoryBarrier2, 4> toCopy{
        transition(colorSheet.handle(), kAsColorTarget, kAsCopySource),
        transition(finishSheet.handle(), kAsColorTarget, kAsCopySource),
        transition(colors.handle(), {}, kAsCopyTarget),
        transition(finishes.handle(), {}, kAsCopyTarget),
    };
    context.barrier(cmd, toCopy);
    copySheetToLayers(cmd, colorSheet.handle(), colors.handle(), kSurfaceSheet);
    copySheetToLayers(cmd, finishSheet.handle(), finishes.handle(), kSurfaceSheet);
    buildMips(context, cmd, colors.handle(), kSurfaceSheet);
    buildMips(context, cmd, finishes.handle(), kSurfaceSheet);
    uploader.submit();
    context.waitIdle();
}

void MaterialLibrary::bakeDetails(Uploader& uploader)
{
    const Image sheet(context.deviceRef(),
                      imageInfo(kDetailSheet, kFinishFormat, VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT),
                      VK_IMAGE_ASPECT_COLOR_BIT);
    details = Image(context.deviceRef(),
                    imageInfo({ kDetailSize, kDetailSize }, kFinishFormat,
                              VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT,
                              VK_SAMPLE_COUNT_1_BIT, kDetailSheetLayout.mips(), kDetailLayers),
                    VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(details.handle(), "block surface details");
    const UniquePipelineLayout pipelineLayout =
        Gfx::createLayout(context.device(), {}, { VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(std::uint32_t) });
    const UniquePipeline pipeline = createPipeline(context, { .vertexShader = "fullscreen.vert",
                                                              .fragmentShader = "detail_bake.frag",
                                                              .layout = pipelineLayout.get(),
                                                              .colorFormat = kFinishFormat });
    const VkCommandBuffer cmd = uploader.commands();
    const VkImageMemoryBarrier2 begin = transition(sheet.handle(), {}, kAsColorTarget);
    context.barrier(cmd, { &begin, 1 });
    const VkRenderingAttachmentInfo attachment = colorAttachment(sheet.view(), VK_ATTACHMENT_LOAD_OP_CLEAR);
    const VkRenderingInfo rendering{ .sType = VK_STRUCTURE_TYPE_RENDERING_INFO,
                                     .renderArea = { { 0, 0 }, kDetailSheet },
                                     .layerCount = 1,
                                     .colorAttachmentCount = 1,
                                     .pColorAttachments = &attachment };
    context.beginRendering(cmd, rendering);
    setViewport(cmd, kDetailSheet);
    vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline.get());
    vkCmdPushConstants(cmd, pipelineLayout.get(), VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(kDetailColumns), &kDetailColumns);
    vkCmdDraw(cmd, 3, 1, 0, 0);
    context.endRendering(cmd);
    const std::array<VkImageMemoryBarrier2, 2> toCopy{ transition(sheet.handle(), kAsColorTarget, kAsCopySource),
                                                       transition(details.handle(), {}, kAsCopyTarget) };
    context.barrier(cmd, toCopy);
    copySheetToLayers(cmd, sheet.handle(), details.handle(), kDetailSheetLayout);
    buildMips(context, cmd, details.handle(), kDetailSheetLayout);
    uploader.submit();
    context.waitIdle();
}

UniqueSampler MaterialLibrary::createSampler(float wanted) const
{
    const float anisotropy = context.anisotropy() ? std::min(wanted, context.limits().maxSamplerAnisotropy) : 1.0f;
    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .anisotropyEnable = anisotropy > 1.0f ? VK_TRUE : VK_FALSE,
                                           .maxAnisotropy = anisotropy,
                                           .maxLod = VK_LOD_CLAMP_NONE };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(materials)");
    return { context.device(), handle };
}

void MaterialLibrary::writeTextures()
{
    colorSampler = createSampler(kColorAnisotropy);
    finishSampler = createSampler(kFinishAnisotropy);
    detailSampler = createSampler(1.0f);
    const std::array<VkDescriptorImageInfo, 3> images{ {
        { colorSampler.get(), colors.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { finishSampler.get(), finishes.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        { detailSampler.get(), details.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
    } };
    std::array<VkWriteDescriptorSet, images.size()> writes{};
    for (std::uint32_t i = 0; i < images.size(); ++i)
        writes[i] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                      .dstSet = descriptor,
                      .dstBinding = i + 1,
                      .descriptorCount = 1,
                      .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                      .pImageInfo = &images[i] };
    vkUpdateDescriptorSets(context.device(), static_cast<std::uint32_t>(writes.size()), writes.data(), 0, nullptr);
}
}

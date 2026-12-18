#include "MaterialAtlas.hpp"

#include "TgaImage.hpp"
#include "VulkanCheck.hpp"
#include "engine/core/Log.hpp"
#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <span>
#include <stdexcept>
#include <string>

namespace Engine::Gfx {

namespace {
// A switch stalls the GPU, so keep them apart while the camera is moving.
constexpr double kMinSecondsBetweenChanges = 0.35;

struct MapSource {
    const char* file;
    VkFormat format;
    MipFilter filter;
};

// Order matches the sampler bindings in shaders/shared.glsl.
constexpr std::array<MapSource, MaterialAtlas::kMapCount> kSources{ {
    { "assets/textures/voxel_atlas_basecolor.tga", VK_FORMAT_R8G8B8A8_SRGB, MipFilter::SrgbColor },
    { "assets/textures/voxel_atlas_normal.tga", VK_FORMAT_R8G8B8A8_UNORM, MipFilter::NormalMap },
    { "assets/textures/voxel_atlas_metalrough.tga", VK_FORMAT_R8G8B8A8_UNORM, MipFilter::LinearData },
    { "assets/textures/voxel_atlas_occlusion.tga", VK_FORMAT_R8G8B8A8_UNORM, MipFilter::LinearData },
} };

std::vector<TextureMipLevel> loadMips(const MapSource& source)
{
    using namespace Voxel;
    const RgbaImage image = loadTga(source.file);
    if (image.width != kAtlasWidth || image.height != kAtlasHeight)
        throw std::runtime_error(std::string("Texture atlas must be ") + std::to_string(kAtlasWidth) + "x" + std::to_string(kAtlasHeight) +
                                 ": " + source.file);

    TextureMipOptions options{
        .filter = source.filter,
        .maxLevels = kTextureMipLevelCount,
        .tileColumns = kAtlasColumns,
        .tileRows = kAtlasRows,
        .tileCellSize = kAtlasCellSize,
        .tileGutter = kAtlasGutter,
        .tileContentSize = kAtlasTileSize,
    };
    // Only base colour carries the alpha mask that must not thin out with distance.
    if (source.filter == MipFilter::SrgbColor) {
        options.preserveAlphaCoverage = true;
        options.alphaCoverageTiles.assign(kCutoutTiles.begin(), kCutoutTiles.end());
    }
    return buildTextureMipChain(image.width, image.height, image.pixels, options);
}
}  // namespace

MaterialAtlas::MaterialAtlas(VulkanContext& context, Uploader& uploader, const GraphicsSettings& settings)
    : context(context), uploader(uploader)
{
    const VkDevice device = context.device();

    std::array<VkDescriptorSetLayoutBinding, kMapCount> bindings{};
    for (std::uint32_t i = 0; i < kMapCount; ++i)
        bindings[i] = { .binding = i,
                        .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                        .descriptorCount = 1,
                        .stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT };
    layout = createDescriptorSetLayout(device, bindings);

    const VkDescriptorPoolSize poolSize{ VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kMapCount };
    pool = createDescriptorPool(device, 1, { &poolSize, 1 });
    descriptorSet = allocateDescriptorSet(device, pool.get(), layout.get());

    // The image views only hold resident levels, so the LOD needs no clamp.
    // Pixelated: texels stay sharp when a block is close, but distant blocks still
    // blend between mip levels. Anisotropic filtering keeps the ground sharp at a slant.
    const float anisotropy = std::min(static_cast<float>(settings.anisotropy), context.maxAnisotropy());
    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter =
                                               settings.textureFilter == TextureFilter::Pixelated ? VK_FILTER_NEAREST : VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .anisotropyEnable = anisotropy > 1.0f ? VK_TRUE : VK_FALSE,
                                           .maxAnisotropy = std::max(anisotropy, 1.0f),
                                           .maxLod = VK_LOD_CLAMP_NONE };
    VkSampler handle{};
    vkCheck(vkCreateSampler(device, &samplerInfo, nullptr, &handle), "vkCreateSampler");
    sampler = { device, handle };

    for (std::uint32_t i = 0; i < kMapCount; ++i) {
        maps[i].format = kSources[i].format;
        maps[i].mips = loadMips(kSources[i]);
    }
    makeResident(baseMip);
}

void MaterialAtlas::makeResident(std::uint32_t mip)
{
    std::array<VkDescriptorImageInfo, kMapCount> images{};
    std::array<VkWriteDescriptorSet, kMapCount> writes{};

    for (std::uint32_t i = 0; i < kMapCount; ++i) {
        Map& map = maps[i];
        const std::span<const TextureMipLevel> levels = std::span(map.mips).subspan(mip);
        const VkImageCreateInfo info{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                      .imageType = VK_IMAGE_TYPE_2D,
                                      .format = map.format,
                                      .extent = { levels.front().width, levels.front().height, 1 },
                                      .mipLevels = static_cast<std::uint32_t>(levels.size()),
                                      .arrayLayers = 1,
                                      .samples = VK_SAMPLE_COUNT_1_BIT,
                                      .tiling = VK_IMAGE_TILING_OPTIMAL,
                                      .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
        map.image = Image(context.deviceRef(), info, VK_IMAGE_ASPECT_COLOR_BIT);
        uploader.toImage(map.image.handle(), levels);

        images[i] = { sampler.get(), map.image.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
        writes[i] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                      .dstSet = descriptorSet,
                      .dstBinding = i,
                      .descriptorCount = 1,
                      .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                      .pImageInfo = &images[i] };
    }
    vkUpdateDescriptorSets(context.device(), kMapCount, writes.data(), 0, nullptr);
    baseMip = mip;
}

void MaterialAtlas::stream(float nearestDistance, double timeSeconds)
{
    const std::uint32_t target = updateTextureMipResidency(baseMip, nearestDistance);
    if (target == baseMip || timeSeconds - lastChangeSeconds < kMinSecondsBetweenChanges)
        return;

    // The old images and the descriptor set may be in use by frames in flight.
    context.waitIdle();
    makeResident(target);
    uploader.submit();

    lastChangeSeconds = timeSeconds;
    logInfo("Texture streaming: base mip {}, nearest geometry {:.1f} blocks", target, nearestDistance);
}

}  // namespace Engine::Gfx

#include "InterfaceTextures.hpp"

#include "Commands.hpp"
#include "VulkanCheck.hpp"

#include <algorithm>
#include <array>
#include <bit>
#include <vector>

namespace Engine::Gfx {
namespace {
std::vector<std::byte> halved(const std::vector<std::byte>& pixels, VkExtent2D size)
{
    const VkExtent2D half{ std::max(size.width / 2, 1u), std::max(size.height / 2, 1u) };
    std::vector<std::byte> out(std::size_t{ half.width } * half.height);
    const auto at = [&](std::uint32_t x, std::uint32_t y) {
        return std::to_integer<std::uint32_t>(
            pixels[std::size_t{ std::min(y, size.height - 1) } * size.width + std::min(x, size.width - 1)]);
    };
    for (std::uint32_t y = 0; y < half.height; ++y) {
        for (std::uint32_t x = 0; x < half.width; ++x) {
            const std::uint32_t sum = at(2 * x, 2 * y) + at(2 * x + 1, 2 * y) + at(2 * x, 2 * y + 1) + at(2 * x + 1, 2 * y + 1);
            out[std::size_t{ y } * half.width + x] = static_cast<std::byte>((sum + 2) / 4);
        }
    }
    return out;
}

Image uploadLetters(VulkanContext& context, Uploader& uploader, const Render::Font& font)
{
    VkExtent2D size{ font.atlasWidth(), font.atlasHeight() };
    std::vector<std::byte> pixels = font.atlas();
    const std::uint32_t mips = std::min<std::uint32_t>(std::bit_width(std::min(size.width, size.height)), 4);
    Image image(
        context.deviceRef(),
        imageInfo(size, VK_FORMAT_R8_UNORM, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT, VK_SAMPLE_COUNT_1_BIT, mips),
        VK_IMAGE_ASPECT_COLOR_BIT);
    context.name(image.handle(), "interface letters");
    for (std::uint32_t mip = 0; mip < mips; ++mip) {
        uploader.toImage(image.handle(), mip, size, pixels);
        if (mip + 1 < mips) {
            pixels = halved(pixels, size);
            size = { std::max(size.width / 2, 1u), std::max(size.height / 2, 1u) };
        }
    }
    return image;
}
}

InterfaceTextures::InterfaceTextures(VulkanContext& context, Uploader& uploader, const Render::Font& font, VkDescriptorImageInfo surfaces)
    : letters(uploadLetters(context, uploader, font))
{
    uploader.submit();
    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_LINEAR,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE,
                                           .maxLod = VK_LOD_CLAMP_NONE };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(interface)");
    sampler = { context.device(), handle };

    constexpr std::uint32_t kTextures = 2;
    std::array<VkDescriptorSetLayoutBinding, kTextures> bindings{};
    for (std::uint32_t i = 0; i < kTextures; ++i)
        bindings[i] = { i, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr };
    layout = createDescriptorSetLayout(context.device(), bindings);
    const std::array<VkDescriptorPoolSize, 1> sizes{ { { VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, kTextures } } };
    pool = createDescriptorPool(context.device(), 1, sizes);
    descriptor = allocateDescriptorSet(context.device(), pool.get(), layout.get());

    const std::array<VkDescriptorImageInfo, kTextures> images{ {
        { sampler.get(), letters.view(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL },
        surfaces,
    } };
    std::array<VkWriteDescriptorSet, kTextures> writes{};
    for (std::uint32_t i = 0; i < kTextures; ++i)
        writes[i] = { .sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET,
                      .dstSet = descriptor,
                      .dstBinding = i,
                      .descriptorCount = 1,
                      .descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER,
                      .pImageInfo = &images[i] };
    vkUpdateDescriptorSets(context.device(), kTextures, writes.data(), 0, nullptr);
}
}

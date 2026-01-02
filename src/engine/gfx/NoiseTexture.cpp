#include "NoiseTexture.hpp"

#include "VulkanCheck.hpp"

#include <cmath>
#include <vector>

namespace Engine::Gfx {
namespace {
float fract(float x) noexcept
{
    return x - std::floor(x);
}
}

float NoiseTexture::cell(int x, int y, int z) noexcept
{
    const auto wrap = [](int v) {
        return static_cast<float>(((v % static_cast<int>(kSize)) + static_cast<int>(kSize)) % static_cast<int>(kSize));
    };
    float px = fract(wrap(x) * 0.1031f);
    float py = fract(wrap(y) * 0.1031f);
    float pz = fract(wrap(z) * 0.1031f);
    const float shift = px * (pz + 31.32f) + py * (py + 31.32f) + pz * (px + 31.32f);
    px += shift;
    py += shift;
    pz += shift;
    return fract((px + py) * pz);
}

NoiseTexture::NoiseTexture(VulkanContext& context, Uploader& uploader)
{
    const auto byteOf = [](int x, int y, int z) { return static_cast<std::byte>(std::lround(cell(x, y, z) * 255.0f)); };
    std::vector<std::byte> values(static_cast<std::size_t>(kSize) * kSize * kSize * 2);
    std::size_t at = 0;
    for (int z = 0; z < static_cast<int>(kSize); ++z)
        for (int y = 0; y < static_cast<int>(kSize); ++y)
            for (int x = 0; x < static_cast<int>(kSize); ++x) {
                values[at++] = byteOf(x, y, z);
                values[at++] = byteOf(x, y, z + 1);
            }

    const VkImageCreateInfo info{ .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
                                  .imageType = VK_IMAGE_TYPE_3D,
                                  .format = VK_FORMAT_R8G8_UNORM,
                                  .extent = { kSize, kSize, kSize },
                                  .mipLevels = 1,
                                  .arrayLayers = 1,
                                  .samples = VK_SAMPLE_COUNT_1_BIT,
                                  .tiling = VK_IMAGE_TILING_OPTIMAL,
                                  .usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT };
    image = Image(context.deviceRef(), info, VK_IMAGE_ASPECT_COLOR_BIT);
    uploader.toVolume(image.handle(), kSize, kSize, kSize, values);

    const VkSamplerCreateInfo samplerInfo{ .sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO,
                                           .magFilter = VK_FILTER_LINEAR,
                                           .minFilter = VK_FILTER_LINEAR,
                                           .mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST,
                                           .addressModeU = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeV = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .addressModeW = VK_SAMPLER_ADDRESS_MODE_REPEAT,
                                           .maxLod = 0.0f };
    VkSampler handle{};
    vkCheck(vkCreateSampler(context.device(), &samplerInfo, nullptr, &handle), "vkCreateSampler(noise)");
    textureSampler = { context.device(), handle };
}
}

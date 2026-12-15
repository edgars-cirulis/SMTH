#pragma once

#include <vulkan/vulkan.h>

namespace VulkanImageFormatPolicy {

// GTAO images are written through storage-image descriptors and later sampled.
// R16_SFLOAT is preferred for bandwidth, but it belongs to the extended storage
// image format set. R32_SFLOAT is the portable core-format fallback.
constexpr VkFormat chooseGtaoStorageFormat(bool shaderStorageImageExtendedFormats,
                                           bool r16StorageSampledSupported,
                                           bool r32StorageSampledSupported)
{
    if (shaderStorageImageExtendedFormats && r16StorageSampledSupported)
        return VK_FORMAT_R16_SFLOAT;
    if (r32StorageSampledSupported)
        return VK_FORMAT_R32_SFLOAT;
    return VK_FORMAT_UNDEFINED;
}

}  // namespace VulkanImageFormatPolicy

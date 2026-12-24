#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>

namespace Engine::Gfx {
inline constexpr VkPipelineStageFlags2 kColorStage = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
inline constexpr VkPipelineStageFlags2 kFragmentStage = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
inline constexpr VkPipelineStageFlags2 kDepthStages =
    VK_PIPELINE_STAGE_2_EARLY_FRAGMENT_TESTS_BIT | VK_PIPELINE_STAGE_2_LATE_FRAGMENT_TESTS_BIT;
inline constexpr VkAccessFlags2 kColorWrite = VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
inline constexpr VkAccessFlags2 kColorReadWrite = VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT;
inline constexpr VkAccessFlags2 kDepthRead = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_READ_BIT;
inline constexpr VkAccessFlags2 kDepthWrite = VK_ACCESS_2_DEPTH_STENCIL_ATTACHMENT_WRITE_BIT;
inline constexpr VkAccessFlags2 kSampledRead = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;

struct ImageUse {
    VkPipelineStageFlags2 stage = VK_PIPELINE_STAGE_2_NONE;
    VkAccessFlags2 access = 0;
    VkImageLayout layout = VK_IMAGE_LAYOUT_UNDEFINED;
};

inline constexpr ImageUse kAsColorTarget{ kColorStage, kColorReadWrite, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL };
inline constexpr ImageUse kAsTexture{ kFragmentStage, kSampledRead, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL };
inline constexpr ImageUse kAsCopySource{ VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_READ_BIT,
                                         VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL };
inline constexpr ImageUse kAsCopyTarget{ VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT, VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                         VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL };
inline constexpr ImageUse kDiscarded{ kColorStage | kFragmentStage | VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT,
                                      kColorWrite | VK_ACCESS_2_TRANSFER_WRITE_BIT, VK_IMAGE_LAYOUT_UNDEFINED };

inline constexpr VkImageSubresourceRange kWholeColor{ VK_IMAGE_ASPECT_COLOR_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };
inline constexpr VkImageSubresourceRange kWholeDepth{ VK_IMAGE_ASPECT_DEPTH_BIT, 0, VK_REMAINING_MIP_LEVELS, 0, VK_REMAINING_ARRAY_LAYERS };

VkImageMemoryBarrier2 transition(VkImage image,
                                 const ImageUse& from,
                                 const ImageUse& to,
                                 const VkImageSubresourceRange& range = kWholeColor);
VkImageCreateInfo imageInfo(VkExtent2D extent,
                            VkFormat format,
                            VkImageUsageFlags usage,
                            VkSampleCountFlagBits samples = VK_SAMPLE_COUNT_1_BIT,
                            std::uint32_t mipLevels = 1,
                            std::uint32_t layers = 1);
VkRenderingAttachmentInfo colorAttachment(VkImageView view, VkAttachmentLoadOp load, VkClearColorValue clear = {});
void setViewport(VkCommandBuffer cmd, VkExtent2D extent);
}

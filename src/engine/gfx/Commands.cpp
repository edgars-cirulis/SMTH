#include "Commands.hpp"

namespace Engine::Gfx {
VkImageMemoryBarrier2 transition(VkImage image, const ImageUse& from, const ImageUse& to, const VkImageSubresourceRange& range)
{
    return { .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
             .srcStageMask = from.stage,
             .srcAccessMask = from.access,
             .dstStageMask = to.stage,
             .dstAccessMask = to.access,
             .oldLayout = from.layout,
             .newLayout = to.layout,
             .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
             .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
             .image = image,
             .subresourceRange = range };
}

VkImageCreateInfo imageInfo(VkExtent2D extent,
                            VkFormat format,
                            VkImageUsageFlags usage,
                            VkSampleCountFlagBits samples,
                            std::uint32_t mipLevels,
                            std::uint32_t layers)
{
    return { .sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO,
             .imageType = VK_IMAGE_TYPE_2D,
             .format = format,
             .extent = { extent.width, extent.height, 1 },
             .mipLevels = mipLevels,
             .arrayLayers = layers,
             .samples = samples,
             .tiling = VK_IMAGE_TILING_OPTIMAL,
             .usage = usage };
}

VkRenderingAttachmentInfo colorAttachment(VkImageView view, VkAttachmentLoadOp load, VkClearColorValue clear)
{
    return { .sType = VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO,
             .imageView = view,
             .imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL,
             .loadOp = load,
             .storeOp = VK_ATTACHMENT_STORE_OP_STORE,
             .clearValue = { .color = clear } };
}

void setViewport(VkCommandBuffer cmd, VkExtent2D extent)
{
    const VkViewport viewport{ 0.0f, 0.0f, float(extent.width), float(extent.height), 0.0f, 1.0f };
    const VkRect2D scissor{ { 0, 0 }, extent };
    vkCmdSetViewport(cmd, 0, 1, &viewport);
    vkCmdSetScissor(cmd, 0, 1, &scissor);
}
}

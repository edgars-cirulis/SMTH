#include "Uploader.hpp"

#include "VulkanCheck.hpp"

#include <cstring>
#include <stdexcept>
#include <vector>

namespace Engine::Gfx {
namespace {
constexpr VkDeviceSize kStagingAlignment = 16;
}

Uploader::Uploader(const VulkanContext& context, VkDeviceSize batchCapacity) : context(context)
{
    const VkDevice device = context.device();
    const VkCommandPoolCreateInfo poolInfo{ .sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO,
                                            .flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT,
                                            .queueFamilyIndex = context.queueFamily() };
    VkCommandPool pool{};
    vkCheck(vkCreateCommandPool(device, &poolInfo, nullptr, &pool), "vkCreateCommandPool");
    commandPool = { device, pool };

    for (Batch& batch : batches) {
        const VkCommandBufferAllocateInfo allocation{ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO,
                                                      .commandPool = pool,
                                                      .level = VK_COMMAND_BUFFER_LEVEL_PRIMARY,
                                                      .commandBufferCount = 1 };
        vkCheck(vkAllocateCommandBuffers(device, &allocation, &batch.cmd), "vkAllocateCommandBuffers");

        const VkFenceCreateInfo fenceInfo{ .sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO, .flags = VK_FENCE_CREATE_SIGNALED_BIT };
        VkFence fence{};
        vkCheck(vkCreateFence(device, &fenceInfo, nullptr, &fence), "vkCreateFence");
        batch.fence = { device, fence };

        batch.staging = Buffer(context.deviceRef(), batchCapacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                               VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    }
}

Uploader::~Uploader()
{
    context.waitIdle();
}

Uploader::Staged Uploader::stage(VkDeviceSize size)
{
    if (size > batches[current].staging.size())
        throw std::runtime_error("Upload is larger than the staging buffer");

    used = (used + kStagingAlignment - 1) & ~(kStagingAlignment - 1);
    if (recording && used + size > batches[current].staging.size())
        submit();

    Batch& batch = batches[current];
    if (!recording) {
        const VkFence fence = batch.fence.get();
        vkCheck(vkWaitForFences(context.device(), 1, &fence, VK_TRUE, UINT64_MAX), "vkWaitForFences(upload)");
        const VkCommandBufferBeginInfo begin{ .sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO,
                                              .flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT };
        vkCheck(vkBeginCommandBuffer(batch.cmd, &begin), "vkBeginCommandBuffer(upload)");
        recording = true;
        used = 0;

        const VkMemoryBarrier2 afterReads{ .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                           .srcStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT | VK_PIPELINE_STAGE_2_DRAW_INDIRECT_BIT,
                                           .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT };
        context.barrier(batch.cmd, {}, { &afterReads, 1 });
    }

    const Staged staged{ batch.cmd, batch.staging.handle(), used, batch.staging.mapped() + used };
    used += size;
    return staged;
}

void Uploader::toBuffer(VkBuffer destination, VkDeviceSize offset, std::span<const std::byte> data)
{
    const Staged staged = stage(data.size());
    std::memcpy(staged.data, data.data(), data.size());
    const VkBufferCopy region{ .srcOffset = staged.offset, .dstOffset = offset, .size = data.size() };
    vkCmdCopyBuffer(staged.cmd, staged.buffer, destination, 1, &region);
}

void Uploader::toImage(VkImage image, std::span<const TextureMipLevel> levels)
{
    VkDeviceSize total = 0;
    for (const TextureMipLevel& level : levels)
        total += level.pixels.size();
    const Staged staged = stage(total);

    std::vector<VkBufferImageCopy> regions;
    VkDeviceSize written = 0;
    for (std::uint32_t mip = 0; mip < levels.size(); ++mip) {
        const TextureMipLevel& level = levels[mip];
        std::memcpy(staged.data + written, level.pixels.data(), level.pixels.size());
        regions.push_back({ .bufferOffset = staged.offset + written,
                            .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = mip, .layerCount = 1 },
                            .imageExtent = { level.width, level.height, 1 } });
        written += level.pixels.size();
    }

    VkImageMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                   .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image,
                                   .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT,
                                                         .levelCount = static_cast<std::uint32_t>(levels.size()),
                                                         .layerCount = 1 } };
    context.barrier(staged.cmd, { &barrier, 1 });

    vkCmdCopyBufferToImage(staged.cmd, staged.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                           static_cast<std::uint32_t>(regions.size()), regions.data());

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    context.barrier(staged.cmd, { &barrier, 1 });
}

void Uploader::toVolume(VkImage image, std::uint32_t width, std::uint32_t height, std::uint32_t depth, std::span<const std::byte> pixels)
{
    const Staged staged = stage(pixels.size());
    std::memcpy(staged.data, pixels.data(), pixels.size());
    const VkBufferImageCopy region{ .bufferOffset = staged.offset,
                                    .imageSubresource = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .mipLevel = 0, .layerCount = 1 },
                                    .imageExtent = { width, height, depth } };

    VkImageMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2,
                                   .dstStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                   .dstAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                   .oldLayout = VK_IMAGE_LAYOUT_UNDEFINED,
                                   .newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                                   .srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED,
                                   .image = image,
                                   .subresourceRange = { .aspectMask = VK_IMAGE_ASPECT_COLOR_BIT, .levelCount = 1, .layerCount = 1 } };
    context.barrier(staged.cmd, { &barrier, 1 });
    vkCmdCopyBufferToImage(staged.cmd, staged.buffer, image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &region);

    barrier.srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_FRAGMENT_SHADER_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_SHADER_SAMPLED_READ_BIT;
    barrier.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    barrier.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
    context.barrier(staged.cmd, { &barrier, 1 });
}

void Uploader::submit()
{
    if (!recording)
        return;
    Batch& batch = batches[current];

    const VkMemoryBarrier2 barrier{ .sType = VK_STRUCTURE_TYPE_MEMORY_BARRIER_2,
                                    .srcStageMask = VK_PIPELINE_STAGE_2_COPY_BIT,
                                    .srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT,
                                    .dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT,
                                    .dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT };
    context.barrier(batch.cmd, {}, { &barrier, 1 });
    vkCheck(vkEndCommandBuffer(batch.cmd), "vkEndCommandBuffer(upload)");

    const VkFence fence = batch.fence.get();
    const VkSubmitInfo submitInfo{ .sType = VK_STRUCTURE_TYPE_SUBMIT_INFO, .commandBufferCount = 1, .pCommandBuffers = &batch.cmd };
    vkCheck(vkResetFences(context.device(), 1, &fence), "vkResetFences(upload)");
    vkCheck(vkQueueSubmit(context.queue(), 1, &submitInfo, fence), "vkQueueSubmit(upload)");

    recording = false;
    current = (current + 1) % batches.size();
}
}

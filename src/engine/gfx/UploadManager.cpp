#include "UploadManager.hpp"

#include "VulkanHelpers.hpp"

#include <cstring>
#include <limits>

VkDeviceSize UploadManager::alignUp(VkDeviceSize v, VkDeviceSize a)
{
    if (a == 0 || (a & (a - 1)) != 0)
        return 0;  // Alignment must be a non-zero power of two.
    const VkDeviceSize mask = a - 1;
    if (v > std::numeric_limits<VkDeviceSize>::max() - mask)
        return 0;
    return (v + mask) & ~mask;
}

void UploadManager::init(VulkanContext& vk, VkDeviceSize perFrameBytes)
{
    VkDevice dev = vk.device();
    VkPhysicalDevice phys = vk.physicalDevice();
    device = dev;
    queue = vk.graphicsQueue();

    frames.clear();
    frames.resize(2);

    for (auto& f : frames) {
        VkCommandPoolCreateInfo pci{};
        pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
        pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
        pci.queueFamilyIndex = vk.graphicsFamilyIndex();
        vkCheck(vkCreateCommandPool(dev, &pci, nullptr, &f.pool), "vkCreateCommandPool(upload)");

        VkCommandBufferAllocateInfo ai{};
        ai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
        ai.commandPool = f.pool;
        ai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
        ai.commandBufferCount = 1;
        vkCheck(vkAllocateCommandBuffers(dev, &ai, &f.cmd), "vkAllocateCommandBuffers(upload)");

        VkFenceCreateInfo fci{};
        fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
        fci.flags = VK_FENCE_CREATE_SIGNALED_BIT;
        vkCheck(vkCreateFence(dev, &fci, nullptr, &f.fence), "vkCreateFence(upload)");

        f.capacity = perFrameBytes;
        createBuffer(dev, phys, f.capacity, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, f.staging, f.stagingMem,
                     "vkCreateBuffer(upload staging)");

        f.mapped = reinterpret_cast<uint8_t*>(mapMemory(dev, f.stagingMem, f.capacity));
    }
}

void UploadManager::shutdown(VulkanContext& vk)
{
    VkDevice dev = vk.device();
    for (auto& f : frames) {
        if (f.mapped) {
            vkUnmapMemory(dev, f.stagingMem);
            f.mapped = nullptr;
        }
        if (f.staging)
            vkDestroyBuffer(dev, f.staging, nullptr);
        if (f.stagingMem)
            vkFreeMemory(dev, f.stagingMem, nullptr);
        if (f.fence)
            vkDestroyFence(dev, f.fence, nullptr);
        if (f.pool)
            vkDestroyCommandPool(dev, f.pool, nullptr);
        f = {};
    }
    frames.clear();
    cur = nullptr;
    currentCmd = VK_NULL_HANDLE;
    device = VK_NULL_HANDLE;
    queue = VK_NULL_HANDLE;
}

void UploadManager::beginFrame(VulkanContext& vk)
{
    if (frames.empty())
        return;
    Frame& f = frames[vk.currentFrameIndex() % frames.size()];
    cur = &f;
    currentCmd = f.cmd;

    VkDevice dev = vk.device();
    vkCheck(vkWaitForFences(dev, 1, &f.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences(upload)");
    vkCheck(vkResetFences(dev, 1, &f.fence), "vkResetFences(upload)");
    vkCheck(vkResetCommandPool(dev, f.pool, 0), "vkResetCommandPool(upload)");
    f.head = 0;
    f.recorded = false;

    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkCheck(vkBeginCommandBuffer(f.cmd, &bi), "vkBeginCommandBuffer(upload)");
}

void UploadManager::endFrame(VulkanContext& vk)
{
    if (!cur)
        return;
    Frame& f = *cur;

    vkCheck(vkEndCommandBuffer(f.cmd), "vkEndCommandBuffer(upload)");

    VkSubmitInfo si{};
    si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
    if (f.recorded) {
        si.commandBufferCount = 1;
        si.pCommandBuffers = &f.cmd;
    }

    vkCheck(vkQueueSubmit(vk.graphicsQueue(), 1, &si, f.fence), "vkQueueSubmit(upload)");

    cur = nullptr;
    currentCmd = VK_NULL_HANDLE;
}

void UploadManager::flushCurrentBatch()
{
    if (!cur || !device || !queue)
        return;

    Frame& f = *cur;
    if (f.recorded) {
        vkCheck(vkEndCommandBuffer(f.cmd), "vkEndCommandBuffer(upload flush)");

        VkSubmitInfo si{ VK_STRUCTURE_TYPE_SUBMIT_INFO };
        si.commandBufferCount = 1;
        si.pCommandBuffers = &f.cmd;
        vkCheck(vkQueueSubmit(queue, 1, &si, f.fence), "vkQueueSubmit(upload flush)");
        vkCheck(vkWaitForFences(device, 1, &f.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences(upload flush)");
        vkCheck(vkResetFences(device, 1, &f.fence), "vkResetFences(upload flush)");
    }

    // All commands using the current staging range have completed, so the
    // same mapped buffer can safely be reused from offset zero.
    vkCheck(vkResetCommandPool(device, f.pool, 0), "vkResetCommandPool(upload flush)");
    VkCommandBufferBeginInfo bi{ VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO };
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
    vkCheck(vkBeginCommandBuffer(f.cmd, &bi), "vkBeginCommandBuffer(upload flush)");
    f.head = 0;
    f.recorded = false;
    currentCmd = f.cmd;
}

UploadManager::Allocation UploadManager::alloc(VkDeviceSize size, VkDeviceSize alignment)
{
    Allocation a{};
    if (!cur)
        return a;

    if (size == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0)
        return a;

    VkDeviceSize off = alignUp(cur->head, alignment);
    if (off < cur->head)
        return a;

    // The staging arena is a batch, not a hard limit on total scene size.
    // Submit and wait when it fills, then reuse it for the next upload batch.
    if (off > cur->capacity || size > cur->capacity - off) {
        if (size > cur->capacity)
            return a; // A single allocation larger than the configured arena needs a larger arena.
        flushCurrentBatch();
        off = alignUp(cur->head, alignment);
        if (off > cur->capacity || size > cur->capacity - off)
            return a;
    }

    a.cpu = cur->mapped + off;
    a.srcOffset = off;
    a.size = size;
    cur->head = off + size;
    return a;
}

void UploadManager::copyToBuffer(VkBuffer dst, VkDeviceSize dstOffset, VkDeviceSize srcOffset, VkDeviceSize size)
{
    if (!cur)
        return;
    VkBufferCopy c{ srcOffset, dstOffset, size };
    vkCmdCopyBuffer(cur->cmd, cur->staging, dst, 1, &c);
    cur->recorded = true;
}

bool UploadManager::uploadToBuffer(VkBuffer dst, VkDeviceSize dstOffset, const void* data, VkDeviceSize size, VkDeviceSize alignment)
{
    Allocation a = alloc(size, alignment);
    if (!a.cpu)
        return false;
    std::memcpy(a.cpu, data, static_cast<size_t>(size));
    copyToBuffer(dst, dstOffset, a.srcOffset, size);
    return true;
}

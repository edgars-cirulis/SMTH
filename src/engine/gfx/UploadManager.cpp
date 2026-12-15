
#include "UploadManager.hpp"

#include "VulkanHelpers.hpp"

#include <cstring>
#include <limits>
#include <stdexcept>

VkDeviceSize UploadManager::alignUp(VkDeviceSize v, VkDeviceSize a)
{
    if (a == 0 || (a & (a - 1)) != 0)
        return 0;

    const VkDeviceSize mask = a - 1;

    if (v > std::numeric_limits<VkDeviceSize>::max() - mask)
        return 0;

    return (v + mask) & ~mask;
}

void UploadManager::init(VulkanContext& vk, VkDeviceSize perFrameBytes)
{
    VkDevice dev = vk.device();
    VkPhysicalDevice phys = vk.physicalDevice();

    if (perFrameBytes == 0)
        throw std::runtime_error("Upload staging capacity cannot be zero");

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

    if (dev)
        vkDeviceWaitIdle(dev);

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
    context = nullptr;
    currentCmd = VK_NULL_HANDLE;
}

void UploadManager::beginFrame(VulkanContext& vk)
{
    if (frames.empty())
        return;

    context = &vk;

    Frame& f = frames[vk.currentFrameIndex() % frames.size()];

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

    cur = &f;
    currentCmd = f.cmd;
}

void UploadManager::flushCurrentBatch()
{
    if (!cur || !context)
        return;

    Frame& f = *cur;
    VkDevice dev = context->device();

    vkCheck(vkEndCommandBuffer(f.cmd), "vkEndCommandBuffer(upload flush)");

    // Only submit when commands were actually recorded.
    if (f.recorded) {
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &f.cmd;

        vkCheck(vkQueueSubmit(context->graphicsQueue(), 1, &si, f.fence), "vkQueueSubmit(upload flush)");

        // The staging memory cannot be reused until the GPU
        // has completed all copies referencing it.
        vkCheck(vkWaitForFences(dev, 1, &f.fence, VK_TRUE, UINT64_MAX), "vkWaitForFences(upload flush)");

        vkCheck(vkResetFences(dev, 1, &f.fence), "vkResetFences(upload flush)");
    }

    vkCheck(vkResetCommandPool(dev, f.pool, 0), "vkResetCommandPool(upload flush)");

    f.head = 0;
    f.recorded = false;

    VkCommandBufferBeginInfo bi{};
    bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
    bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;

    vkCheck(vkBeginCommandBuffer(f.cmd, &bi), "vkBeginCommandBuffer(upload flush)");

    currentCmd = f.cmd;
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

    // Even an empty submission signals the fence so the next
    // beginFrame can safely wait for it.
    vkCheck(vkQueueSubmit(vk.graphicsQueue(), 1, &si, f.fence), "vkQueueSubmit(upload)");

    cur = nullptr;
    currentCmd = VK_NULL_HANDLE;
}

UploadManager::Allocation UploadManager::alloc(VkDeviceSize size, VkDeviceSize alignment)
{
    Allocation a{};

    if (!cur || size == 0 || alignment == 0 || (alignment & (alignment - 1)) != 0)
        return a;

    // A single allocation larger than the entire staging buffer
    // cannot be solved by flushing.
    if (size > cur->capacity)
        return a;

    VkDeviceSize off = alignUp(cur->head, alignment);

    // If the current batch is full, submit it and reuse staging memory.
    if (off < cur->head || off > cur->capacity || size > cur->capacity - off) {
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

void UploadManager::markRecorded()
{
    if (cur)
        cur->recorded = true;
}

void UploadManager::copyToBuffer(VkBuffer dst, VkDeviceSize dstOffset, VkDeviceSize srcOffset, VkDeviceSize size)
{
    if (!cur || !currentCmd)
        return;

    VkBufferCopy c{};
    c.srcOffset = srcOffset;
    c.dstOffset = dstOffset;
    c.size = size;

    vkCmdCopyBuffer(currentCmd, cur->staging, dst, 1, &c);

    // Make the transfer writes visible to later indexed mesh draws. Runtime
    // chunk rebuilds use this path while earlier frames may still be in flight;
    // queue submission order alone is not a memory dependency.
    VkBufferMemoryBarrier2 barrier{ VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER_2 };
    barrier.srcStageMask = VK_PIPELINE_STAGE_2_TRANSFER_BIT;
    barrier.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
    barrier.dstStageMask = VK_PIPELINE_STAGE_2_VERTEX_INPUT_BIT;
    barrier.dstAccessMask = VK_ACCESS_2_VERTEX_ATTRIBUTE_READ_BIT | VK_ACCESS_2_INDEX_READ_BIT;
    barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    barrier.buffer = dst;
    barrier.offset = dstOffset;
    barrier.size = size;
    VkDependencyInfo dependency{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
    dependency.bufferMemoryBarrierCount = 1;
    dependency.pBufferMemoryBarriers = &barrier;
    context->cmdPipelineBarrier2(currentCmd, dependency);

    markRecorded();
}

bool UploadManager::uploadToBuffer(VkBuffer dst, VkDeviceSize dstOffset, const void* data, VkDeviceSize size, VkDeviceSize alignment)
{
    if (!data || size == 0)
        return false;

    Allocation a = alloc(size, alignment);

    if (!a.cpu)
        return false;

    std::memcpy(a.cpu, data, static_cast<size_t>(size));

    copyToBuffer(dst, dstOffset, a.srcOffset, size);

    return true;
}

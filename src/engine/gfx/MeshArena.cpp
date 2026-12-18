#include "MeshArena.hpp"

#include "engine/core/Log.hpp"

#include <algorithm>
#include <stdexcept>
#include <string>

namespace Engine::Gfx {

namespace {
constexpr VkDeviceSize roundUp(VkDeviceSize value, VkDeviceSize multiple)
{
    return (value + multiple - 1) / multiple * multiple;
}
}  // namespace

MeshArena::MeshArena(VulkanContext& context) : context(context) {}

std::uint32_t MeshArena::addPage(VkDeviceSize bytes)
{
    // A mesh larger than a page gets a page of its own.
    const VkDeviceSize size = std::max(kPageBytes, roundUp(bytes, 1024 * 1024));
    Buffer buffer(context.deviceRef(), size,
                  VK_BUFFER_USAGE_VERTEX_BUFFER_BIT | VK_BUFFER_USAGE_INDEX_BUFFER_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                  VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    std::uint32_t index = 0;
    while (index < pages.size() && pages[index].has_value())
        ++index;
    if (index == pages.size())
        pages.emplace_back();
    context.name(buffer.handle(), ("mesh arena page " + std::to_string(index)).c_str());
    pages[index].emplace(std::move(buffer), size);
    logInfo("Mesh arena page {} added: {} MiB", index, size / (1024 * 1024));
    return index;
}

MeshArena::Block MeshArena::allocate(VkDeviceSize bytes)
{
    if (bytes == 0)
        throw std::logic_error("A mesh needs at least one byte");
    const VkDeviceSize size = roundUp(bytes, kAlignment);

    for (std::uint32_t index = 0; index < pages.size(); ++index) {
        if (!pages[index])
            continue;
        if (const auto offset = pages[index]->ranges.allocate(size, kAlignment))
            return { index, *offset, size };
    }
    const std::uint32_t index = addPage(size);
    const auto offset = pages[index]->ranges.allocate(size, kAlignment);
    if (!offset)
        throw std::logic_error("A new mesh arena page cannot hold the mesh it was made for");
    return { index, *offset, size };
}

void MeshArena::release(const Block& block)
{
    // The frame being recorded, and the ones before it, may draw the block.
    released.push_back({ block, context.frameSerial() });
}

void MeshArena::collect()
{
    const std::uint64_t completed = context.completedSerial();
    while (!released.empty() && released.front().serial <= completed) {
        const Block& block = released.front().block;
        pages[block.page]->ranges.free(block.offset, block.size);
        released.pop_front();
    }

    // Empty pages go back to the driver, but one page always stays.
    const bool anyInUse = std::any_of(pages.begin(), pages.end(), [](const auto& page) { return page && !page->ranges.empty(); });
    bool spared = anyInUse;
    for (std::uint32_t index = 0; index < pages.size(); ++index) {
        if (!pages[index] || !pages[index]->ranges.empty())
            continue;
        if (!spared) {
            spared = true;
            continue;
        }
        // Every block of the page was freed, so no frame that is still running draws from it.
        context.retire(std::move(pages[index]->buffer));
        pages[index].reset();
        logInfo("Mesh arena page {} released", index);
    }
}

std::size_t MeshArena::pageCount() const noexcept
{
    return static_cast<std::size_t>(std::count_if(pages.begin(), pages.end(), [](const auto& page) { return page.has_value(); }));
}

VkDeviceSize MeshArena::usedBytes() const noexcept
{
    VkDeviceSize total = 0;
    for (const auto& page : pages)
        if (page)
            total += page->ranges.usedBytes();
    return total;
}

VkDeviceSize MeshArena::capacityBytes() const noexcept
{
    VkDeviceSize total = 0;
    for (const auto& page : pages)
        if (page)
            total += page->ranges.capacity();
    return total;
}

}  // namespace Engine::Gfx

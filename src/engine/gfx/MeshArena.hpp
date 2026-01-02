#pragma once

#include "RangeAllocator.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace Engine::Gfx {
class MeshArena {
   public:
    static constexpr VkDeviceSize kAlignment = 16;
    static constexpr VkDeviceSize kPageBytes = 32ull * 1024 * 1024;

    struct Block {
        std::uint32_t page = 0;
        VkDeviceSize offset = 0;
        VkDeviceSize size = 0;
    };

    explicit MeshArena(VulkanContext& context);

    MeshArena(const MeshArena&) = delete;
    MeshArena& operator=(const MeshArena&) = delete;

    Block allocate(VkDeviceSize bytes);
    void release(const Block& block);
    void collect();

    std::size_t pageSlots() const noexcept { return pages.size(); }
    VkBuffer buffer(std::uint32_t page) const { return pages[page]->buffer.handle(); }
    bool hasPage(std::uint32_t page) const noexcept { return page < pages.size() && pages[page].has_value(); }

    std::size_t pageCount() const noexcept;
    VkDeviceSize usedBytes() const noexcept;
    VkDeviceSize capacityBytes() const noexcept;

   private:
    struct Page {
        Page(Buffer&& buffer, VkDeviceSize size) : buffer(std::move(buffer)), ranges(size) {}
        Buffer buffer;
        RangeAllocator ranges;
    };
    struct Released {
        Block block;
        std::uint64_t serial;
    };

    std::uint32_t addPage(VkDeviceSize bytes);

    VulkanContext& context;
    std::vector<std::optional<Page>> pages;
    std::deque<Released> released;
};
}

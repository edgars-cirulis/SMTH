#pragma once

#include "RangeAllocator.hpp"
#include "Resources.hpp"
#include "VulkanContext.hpp"

#include <cstdint>
#include <deque>
#include <optional>
#include <vector>

namespace Engine::Gfx {

// Chunk meshes live in a few big device-local buffers instead of one allocation
// each: Vulkan only promises about four thousand allocations, and creating one
// per mesh is slow. A mesh is a range inside a page; the range of a mesh that
// was dropped is reused only once every frame that may still draw it has finished.
class MeshArena {
   public:
    // Offsets are multiples of this, which suits every vertex and index type used.
    static constexpr VkDeviceSize kAlignment = 16;
    static constexpr VkDeviceSize kPageBytes = 32ull * 1024 * 1024;

    struct Block {
        std::uint32_t page = 0;
        VkDeviceSize offset = 0;  // Bytes from the start of the page's buffer.
        VkDeviceSize size = 0;
    };

    explicit MeshArena(VulkanContext& context);

    MeshArena(const MeshArena&) = delete;
    MeshArena& operator=(const MeshArena&) = delete;

    // Room for `bytes`, in a new page if the existing ones are full.
    Block allocate(VkDeviceSize bytes);
    // Gives the block back once the frames that may use it are done; see collect().
    void release(const Block& block);
    // Reclaims released blocks whose frames have finished, and drops pages that
    // are empty. Call once per frame.
    void collect();

    // Pages are numbered; a dropped page leaves a hole, so count the numbers
    // with pageSlots() and skip pages without a buffer.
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
        std::uint64_t serial;  // Free once this many frames are complete.
    };

    std::uint32_t addPage(VkDeviceSize bytes);

    VulkanContext& context;
    std::vector<std::optional<Page>> pages;
    std::deque<Released> released;
};

}  // namespace Engine::Gfx

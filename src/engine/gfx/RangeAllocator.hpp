#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace Engine::Gfx {

// Hands out aligned ranges of a fixed-size space, such as one big GPU buffer,
// and takes them back. Free neighbours merge again, and the smallest free range
// that fits is used, which keeps long-running streaming from fragmenting the space.
// Only bookkeeping: it never touches the memory itself.
class RangeAllocator {
   public:
    explicit RangeAllocator(std::uint64_t capacity);

    // The offset of a range of `size` bytes aligned to `alignment` (a power of two),
    // or nothing if no free range is large enough. size must not be zero.
    std::optional<std::uint64_t> allocate(std::uint64_t size, std::uint64_t alignment = 1);
    // Returns a range given out by allocate() with the same size. Throws
    // std::logic_error for a range that is not (entirely) in use.
    void free(std::uint64_t offset, std::uint64_t size);

    std::uint64_t capacity() const noexcept { return total; }
    std::uint64_t usedBytes() const noexcept { return used; }
    std::uint64_t freeBytes() const noexcept { return total - used; }
    bool empty() const noexcept { return used == 0; }
    std::uint64_t largestFreeRange() const noexcept { return freeBySize.empty() ? 0 : freeBySize.rbegin()->first; }

   private:
    void addFree(std::uint64_t offset, std::uint64_t size);
    void removeFree(std::map<std::uint64_t, std::uint64_t>::iterator range);

    std::uint64_t total;
    std::uint64_t used = 0;
    std::map<std::uint64_t, std::uint64_t> freeByOffset;           // offset -> size
    std::set<std::pair<std::uint64_t, std::uint64_t>> freeBySize;  // (size, offset)
};

}  // namespace Engine::Gfx

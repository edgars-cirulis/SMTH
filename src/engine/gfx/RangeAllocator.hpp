#pragma once

#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <utility>

namespace Engine::Gfx {
class RangeAllocator {
   public:
    explicit RangeAllocator(std::uint64_t capacity);

    std::optional<std::uint64_t> allocate(std::uint64_t size, std::uint64_t alignment = 1);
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
    std::map<std::uint64_t, std::uint64_t> freeByOffset;
    std::set<std::pair<std::uint64_t, std::uint64_t>> freeBySize;
};
}

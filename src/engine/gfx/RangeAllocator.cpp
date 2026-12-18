#include "RangeAllocator.hpp"

#include <stdexcept>

namespace Engine::Gfx {

namespace {
constexpr std::uint64_t alignUp(std::uint64_t value, std::uint64_t alignment)
{
    return (value + alignment - 1) & ~(alignment - 1);
}
}  // namespace

RangeAllocator::RangeAllocator(std::uint64_t capacity) : total(capacity)
{
    if (capacity > 0)
        addFree(0, capacity);
}

void RangeAllocator::addFree(std::uint64_t offset, std::uint64_t size)
{
    freeByOffset.emplace(offset, size);
    freeBySize.emplace(size, offset);
}

void RangeAllocator::removeFree(std::map<std::uint64_t, std::uint64_t>::iterator range)
{
    freeBySize.erase({ range->second, range->first });
    freeByOffset.erase(range);
}

std::optional<std::uint64_t> RangeAllocator::allocate(std::uint64_t size, std::uint64_t alignment)
{
    if (size == 0)
        throw std::logic_error("RangeAllocator: a range needs at least one byte");
    if (alignment == 0 || (alignment & (alignment - 1)) != 0)
        throw std::logic_error("RangeAllocator: the alignment must be a power of two");

    // Smallest first: the first range that still fits after aligning is the best fit.
    for (auto candidate = freeBySize.lower_bound({ size, 0 }); candidate != freeBySize.end(); ++candidate) {
        const std::uint64_t rangeSize = candidate->first;
        const std::uint64_t rangeOffset = candidate->second;
        const std::uint64_t start = alignUp(rangeOffset, alignment);
        const std::uint64_t padding = start - rangeOffset;
        if (padding + size > rangeSize)
            continue;

        removeFree(freeByOffset.find(rangeOffset));
        if (padding > 0)
            addFree(rangeOffset, padding);
        const std::uint64_t rest = rangeSize - padding - size;
        if (rest > 0)
            addFree(start + size, rest);
        used += size;
        return start;
    }
    return std::nullopt;
}

void RangeAllocator::free(std::uint64_t offset, std::uint64_t size)
{
    if (size == 0 || offset > total || size > total - offset)
        throw std::logic_error("RangeAllocator: the range is outside the space");

    auto next = freeByOffset.lower_bound(offset);
    if (next != freeByOffset.end() && next->first < offset + size)
        throw std::logic_error("RangeAllocator: the range is already free");
    auto previous = next;
    const bool hasPrevious = next != freeByOffset.begin();
    if (hasPrevious) {
        --previous;
        if (previous->first + previous->second > offset)
            throw std::logic_error("RangeAllocator: the range is already free");
    }

    std::uint64_t start = offset;
    std::uint64_t length = size;
    if (hasPrevious && previous->first + previous->second == offset) {
        start = previous->first;
        length += previous->second;
        removeFree(previous);
    }
    if (next != freeByOffset.end() && offset + size == next->first) {
        length += next->second;
        removeFree(next);
    }
    addFree(start, length);
    used -= size;
}

}  // namespace Engine::Gfx

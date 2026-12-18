// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/gfx/RangeAllocator.hpp"

#include <algorithm>
#include <cassert>
#include <cstdint>
#include <iostream>
#include <random>
#include <stdexcept>
#include <vector>

using Engine::Gfx::RangeAllocator;

namespace {

template <typename Function>
bool throwsLogicError(Function&& function)
{
    try {
        function();
    } catch (const std::logic_error&) {
        return true;
    }
    return false;
}

struct Live {
    std::uint64_t offset;
    std::uint64_t size;
};

}  // namespace

int main()
{
    // Basics: exact fits, exhaustion, and merging back into one range.
    {
        RangeAllocator allocator(1024);
        assert(allocator.largestFreeRange() == 1024 && allocator.empty());
        const auto a = allocator.allocate(256);
        const auto b = allocator.allocate(256);
        const auto c = allocator.allocate(512);
        assert(a && b && c && *a == 0 && *b == 256 && *c == 512);
        assert(!allocator.allocate(1) && allocator.freeBytes() == 0);

        allocator.free(*b, 256);
        assert(allocator.largestFreeRange() == 256);
        allocator.free(*a, 256);
        assert(allocator.largestFreeRange() == 512);  // Merged with its neighbour.
        allocator.free(*c, 512);
        assert(allocator.empty() && allocator.largestFreeRange() == 1024);
        assert(allocator.allocate(1024) == 0);
    }

    // The smallest range that fits is used, so a big hole stays big.
    {
        RangeAllocator allocator(1000);
        const auto first = allocator.allocate(100);
        const auto wall1 = allocator.allocate(10);
        const auto second = allocator.allocate(400);
        const auto wall2 = allocator.allocate(10);
        assert(first && wall1 && second && wall2);
        allocator.free(*first, 100);   // A hole of 100 at the start.
        allocator.free(*second, 400);  // A hole of 400 after the first wall.
        const auto small = allocator.allocate(60);
        assert(small && *small == 0);  // Took the 100 hole, not the 400 one.
        assert(allocator.largestFreeRange() >= 400);
    }

    // Alignment: offsets are multiples, padding stays usable.
    {
        RangeAllocator allocator(4096);
        assert(allocator.allocate(3, 1) == 0);
        const auto aligned = allocator.allocate(64, 256);
        assert(aligned && *aligned % 256 == 0 && *aligned == 256);
        const auto filler = allocator.allocate(100, 1);  // Goes into the padding in front.
        assert(filler && *filler == 3);
        assert(throwsLogicError([&] { allocator.allocate(8, 3); }));
        assert(throwsLogicError([&] { allocator.allocate(0); }));
    }

    // Misuse is reported.
    {
        RangeAllocator allocator(100);
        const auto a = allocator.allocate(40);
        assert(a);
        allocator.free(*a, 40);
        assert(throwsLogicError([&] { allocator.free(*a, 40); }));  // Twice.
        assert(throwsLogicError([&] { allocator.free(90, 20); }));  // Beyond the end.
        assert(throwsLogicError([&] { allocator.free(10, 5); }));   // Inside free space.
    }

    // Random use against a bitmap of what is in use.
    {
        constexpr std::uint64_t kCapacity = 1 << 16;
        RangeAllocator allocator(kCapacity);
        std::vector<bool> used(kCapacity, false);
        std::vector<Live> live;
        std::mt19937_64 random(1234);
        std::uint64_t usedBytes = 0;

        for (int step = 0; step < 20000; ++step) {
            const bool allocate = live.empty() || random() % 100 < 55;
            if (allocate) {
                const std::uint64_t size = 1 + random() % 700;
                const std::uint64_t alignment = std::uint64_t(1) << (random() % 6);
                if (const auto offset = allocator.allocate(size, alignment)) {
                    assert(*offset % alignment == 0 && *offset + size <= kCapacity);
                    for (std::uint64_t i = *offset; i < *offset + size; ++i) {
                        assert(!used[i]);  // No overlap with anything live.
                        used[i] = true;
                    }
                    live.push_back({ *offset, size });
                    usedBytes += size;
                } else {
                    // Refusing is only right when no hole is big enough.
                    assert(allocator.largestFreeRange() < size + alignment - 1 || allocator.freeBytes() < size + alignment - 1);
                }
            } else {
                const std::size_t pick = random() % live.size();
                const Live victim = live[pick];
                live[pick] = live.back();
                live.pop_back();
                allocator.free(victim.offset, victim.size);
                for (std::uint64_t i = victim.offset; i < victim.offset + victim.size; ++i)
                    used[i] = false;
                usedBytes -= victim.size;
            }
            assert(allocator.usedBytes() == usedBytes);
        }

        // Everything back: one single free range again, proof that merging is complete.
        for (const Live& item : live)
            allocator.free(item.offset, item.size);
        assert(allocator.empty() && allocator.largestFreeRange() == kCapacity);
    }

    std::cout << "RangeAllocator smoke passed\n";
    return 0;
}

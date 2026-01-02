#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace Engine::Render {
class FrameStats {
   public:
    static constexpr std::size_t kCapacity = 120;

    void add(float seconds)
    {
        history[next] = std::max(seconds * 1000.0f, 0.001f);
        next = (next + 1) % kCapacity;
        used = std::min(used + 1, kCapacity);
    }

    std::size_t size() const noexcept { return used; }
    float sample(std::size_t index) const noexcept { return history[(next + kCapacity - used + index) % kCapacity]; }
    float latestMs() const noexcept { return used ? sample(used - 1) : 0.0f; }
    float fps() const noexcept { return used ? 1000.0f / latestMs() : 0.0f; }
    float p95Ms() const
    {
        if (!used)
            return 0.0f;
        std::array<float, kCapacity> sorted = history;
        std::sort(sorted.begin(), sorted.begin() + static_cast<std::ptrdiff_t>(used));
        const auto rank = static_cast<std::size_t>(std::ceil(0.95 * static_cast<double>(used)));
        return sorted[rank - 1];
    }

   private:
    std::array<float, kCapacity> history{};
    std::size_t next = 0;
    std::size_t used = 0;
};
}

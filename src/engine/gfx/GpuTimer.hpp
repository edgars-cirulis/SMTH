#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstdint>

namespace Engine::Gfx {

// Times the parts of a frame on the GPU with timestamp queries. One pool per frame slot;
// the numbers of a slot are read when the slot is used again, so they are two frames old.
class GpuTimer {
   public:
    // The points of a frame, in the order they are recorded.
    enum Mark : std::uint32_t { FrameStart, ShadowsDone, SceneDone, BloomDone, FrameEnd, MarkCount };

    struct Timings {
        bool valid = false;
        float shadowMs = 0.0f;
        float sceneMs = 0.0f;
        float bloomMs = 0.0f;
        float compositeMs = 0.0f;  // Tone mapping, the vignette and the overlay.
        float totalMs = 0.0f;
    };

    explicit GpuTimer(VulkanContext& context);

    bool enabled() const noexcept { return context.timestampsSupported(); }
    // Call after the slot's fence was waited for, i.e. right after beginFrame(). Reads what the
    // slot's last frame measured and folds it into the smoothed timings.
    void collect(std::uint32_t slot);
    // Resets the slot's queries and writes the first mark; first call of a frame's commands.
    void begin(VkCommandBuffer cmd, std::uint32_t slot);
    void mark(VkCommandBuffer cmd, std::uint32_t slot, Mark point);

    // Averaged over the last frames, so that the numbers are readable.
    const Timings& timings() const noexcept { return smoothed; }

   private:
    VulkanContext& context;
    std::array<UniqueQueryPool, kFramesInFlight> pools;
    std::array<bool, kFramesInFlight> recorded{};  // Whether the slot's pool holds a finished frame.
    Timings smoothed;
};

}  // namespace Engine::Gfx

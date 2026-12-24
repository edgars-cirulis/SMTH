#pragma once

#include "Resources.hpp"
#include "VulkanContext.hpp"

#include <array>
#include <cstdint>

namespace Engine::Gfx {
class GpuTimer {
   public:
    enum Mark : std::uint32_t {
        FrameStart,
        ShadowsDone,
        VoxelsDone,
        SkyDone,
        LightingDone,
        WaterDone,
        EffectsDone,
        BloomDone,
        FrameEnd,
        MarkCount
    };

    struct Timings {
        bool valid = false;
        float shadowMs = 0.0f;
        float sceneMs = 0.0f;
        float voxelsMs = 0.0f;
        float skyMs = 0.0f;
        float waterMs = 0.0f;
        float effectsMs = 0.0f;
        float bloomMs = 0.0f;
        float compositeMs = 0.0f;
        float totalMs = 0.0f;
    };

    explicit GpuTimer(VulkanContext& context);

    bool enabled() const noexcept { return context.timestampsSupported(); }
    void collect(std::uint32_t slot);
    void begin(VkCommandBuffer cmd, std::uint32_t slot);
    void mark(VkCommandBuffer cmd, std::uint32_t slot, Mark point);

    const Timings& timings() const noexcept { return smoothed; }

   private:
    VulkanContext& context;
    std::array<UniqueQueryPool, kFramesInFlight> pools;
    std::array<bool, kFramesInFlight> recorded{};
    Timings smoothed;
};
}

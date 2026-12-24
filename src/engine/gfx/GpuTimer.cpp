#include "GpuTimer.hpp"

#include "VulkanCheck.hpp"

#include <algorithm>

namespace Engine::Gfx {
namespace {
constexpr float kSmoothing = 0.1f;
}

GpuTimer::GpuTimer(VulkanContext& context) : context(context)
{
    if (!enabled())
        return;
    const VkQueryPoolCreateInfo info{ .sType = VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO,
                                      .queryType = VK_QUERY_TYPE_TIMESTAMP,
                                      .queryCount = MarkCount };
    for (UniqueQueryPool& pool : pools) {
        VkQueryPool handle{};
        vkCheck(vkCreateQueryPool(context.device(), &info, nullptr, &handle), "vkCreateQueryPool");
        pool = { context.device(), handle };
        context.name(handle, "frame timestamps");
    }
}

void GpuTimer::collect(std::uint32_t slot)
{
    if (!enabled() || !recorded[slot])
        return;
    recorded[slot] = false;

    std::array<std::uint64_t, MarkCount> ticks{};
    const VkResult result = vkGetQueryPoolResults(context.device(), pools[slot].get(), 0, MarkCount, sizeof(ticks), ticks.data(),
                                                  sizeof(std::uint64_t), VK_QUERY_RESULT_64_BIT);
    if (result != VK_SUCCESS)
        return;

    const std::uint64_t mask = context.timestampMask();
    const double millisecondsPerTick = context.timestampNanoseconds() * 1e-6;
    const auto between = [&](Mark from, Mark to) {
        return static_cast<float>(static_cast<double>((ticks[to] - ticks[from]) & mask) * millisecondsPerTick);
    };
    const float shadow = between(FrameStart, ShadowsDone);
    const float voxels = between(ShadowsDone, VoxelsDone);
    const float sky = between(VoxelsDone, SkyDone);
    const float water = between(LightingDone, WaterDone);
    const float scene = voxels + sky + water;
    const float effects = between(SkyDone, LightingDone) + between(WaterDone, EffectsDone);
    const float bloom = between(EffectsDone, BloomDone);
    const float composite = between(BloomDone, FrameEnd);
    const float total = between(FrameStart, FrameEnd);

    const auto blend = [&](float old, float fresh) { return smoothed.valid ? old + (fresh - old) * kSmoothing : fresh; };
    smoothed.shadowMs = blend(smoothed.shadowMs, shadow);
    smoothed.sceneMs = blend(smoothed.sceneMs, scene);
    smoothed.voxelsMs = blend(smoothed.voxelsMs, voxels);
    smoothed.skyMs = blend(smoothed.skyMs, sky);
    smoothed.waterMs = blend(smoothed.waterMs, water);
    smoothed.effectsMs = blend(smoothed.effectsMs, effects);
    smoothed.bloomMs = blend(smoothed.bloomMs, bloom);
    smoothed.compositeMs = blend(smoothed.compositeMs, composite);
    smoothed.totalMs = blend(smoothed.totalMs, total);
    smoothed.valid = true;
}

void GpuTimer::begin(VkCommandBuffer cmd, std::uint32_t slot)
{
    if (!enabled())
        return;
    vkCmdResetQueryPool(cmd, pools[slot].get(), 0, MarkCount);
    mark(cmd, slot, FrameStart);
}

void GpuTimer::mark(VkCommandBuffer cmd, std::uint32_t slot, Mark point)
{
    if (!enabled())
        return;
    context.writeTimestamp(cmd, pools[slot].get(), point);
    if (point == FrameEnd)
        recorded[slot] = true;
}
}

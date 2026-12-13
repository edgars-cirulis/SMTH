#pragma once

namespace VulkanFeaturePolicy {

struct DrawIndirectCountPath {
    bool supported = false;
    bool useExtension = false;
    bool enableCoreFeature = false;
};

// Prefer the Vulkan 1.2 feature path when its feature bit is supported.
// Otherwise use VK_KHR_draw_indirect_count when the extension is advertised.
// On pre-1.2 devices, enabling the KHR extension is the available path.
constexpr DrawIndirectCountPath chooseDrawIndirectCountPath(bool api12, bool khrExtensionAvailable, bool coreFeatureSupported) noexcept
{
    if (api12 && coreFeatureSupported)
        return { true, false, true };
    if (khrExtensionAvailable)
        return { true, true, false };
    return {};
}

// The engine's GPU culler writes non-zero firstInstance values and may emit
// several indexed indirect commands into one draw call.
constexpr bool supportsGpuDrivenIndirect(bool drawIndirectCount, bool multiDrawIndirect, bool drawIndirectFirstInstance) noexcept
{
    return drawIndirectCount && multiDrawIndirect && drawIndirectFirstInstance;
}

}  // namespace VulkanFeaturePolicy

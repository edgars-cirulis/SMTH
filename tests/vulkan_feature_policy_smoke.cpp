// These smoke tests use assert for both checks and setup; keep assertions
// active even when the project is configured as Release/RelWithDebInfo.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/gfx/VulkanFeaturePolicy.hpp"

#include <cassert>

int main()
{
    using VulkanFeaturePolicy::chooseDrawIndirectCountPath;

    // Vulkan 1.2+ core path requires the queried drawIndirectCount feature bit.
    {
        const auto path = chooseDrawIndirectCountPath(true, false, true);
        assert(path.supported);
        assert(!path.useExtension);
        assert(path.enableCoreFeature);
    }

    // Core API 1.2 alone is not enough when the feature bit is false.
    {
        const auto path = chooseDrawIndirectCountPath(true, false, false);
        assert(!path.supported);
        assert(!path.useExtension);
        assert(!path.enableCoreFeature);
    }

    // The KHR extension remains a valid route when the core feature is absent.
    {
        const auto path = chooseDrawIndirectCountPath(true, true, false);
        assert(path.supported);
        assert(path.useExtension);
        assert(!path.enableCoreFeature);
    }

    // Before Vulkan 1.2, the KHR extension is the only supported route.
    {
        const auto path = chooseDrawIndirectCountPath(false, true, false);
        assert(path.supported);
        assert(path.useExtension);
        assert(!path.enableCoreFeature);
    }

    // A pre-1.2 device without the extension must not report support.
    {
        const auto path = chooseDrawIndirectCountPath(false, false, false);
        assert(!path.supported);
        assert(!path.useExtension);
        assert(!path.enableCoreFeature);
    }

    // GPU-driven submission additionally needs multiple commands per call and
    // non-zero firstInstance values (the culling shader writes transformIndex).
    assert(VulkanFeaturePolicy::supportsGpuDrivenIndirect(true, true, true));
    assert(!VulkanFeaturePolicy::supportsGpuDrivenIndirect(false, true, true));
    assert(!VulkanFeaturePolicy::supportsGpuDrivenIndirect(true, false, true));
    assert(!VulkanFeaturePolicy::supportsGpuDrivenIndirect(true, true, false));

    return 0;
}

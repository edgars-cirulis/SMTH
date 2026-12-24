#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/DynamicResolution.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using Engine::Render::DynamicResolution;

namespace {
struct FakeGpu {
    float fixedMs;
    float perFullFrameMs;
    float ms(float scale) const { return fixedMs + perFullFrameMs * scale * scale; }
};

struct Run {
    int changes = 0;
    float lastScale = 0.0f;
    float lowestScale = 10.0f;
};

Run simulate(DynamicResolution& controller, const FakeGpu& gpu, float seconds, float fps = 60.0f)
{
    Run run;
    run.lastScale = controller.scale();
    for (float t = 0.0f; t < seconds; t += 1.0f / fps) {
        const float scale = controller.update(gpu.ms(controller.scale()), 1.0f / fps);
        if (scale != run.lastScale)
            ++run.changes;
        run.lastScale = scale;
        run.lowestScale = std::min(run.lowestScale, scale);
    }
    return run;
}
}

int main()
{
    constexpr float kTarget = 1000.0f / 60.0f;

    {
        DynamicResolution controller(1.0f, kTarget);
        const Run run = simulate(controller, { 2.0f, 8.0f }, 30.0f);
        assert(run.changes == 0 && controller.scale() == 1.0f);
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        const FakeGpu gpu{ 4.0f, 26.0f };
        const Run run = simulate(controller, gpu, 30.0f);
        assert(controller.scale() < 1.0f && controller.scale() >= 0.5f);
        assert(gpu.ms(controller.scale()) <= kTarget * 1.04f);
        assert(run.changes >= 1 && run.changes <= 6);
        const Run later = simulate(controller, gpu, 30.0f);
        assert(later.changes == 0);
        std::cout << "30 ms at full scale: settles at " << controller.scale() << " after " << run.changes << " changes, "
                  << gpu.ms(controller.scale()) << " ms\n";
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        simulate(controller, { 10.0f, 60.0f }, 60.0f);
        assert(controller.scale() == 0.5f);
    }

    {
        DynamicResolution controller(1.5f, kTarget);
        assert(controller.scale() == 1.5f);
        simulate(controller, { 10.0f, 80.0f }, 60.0f);
        assert(controller.scale() == 0.75f);
        DynamicResolution small(0.5f, kTarget);
        assert(small.scale() == 0.5f);
        simulate(small, { 10.0f, 80.0f }, 60.0f);
        assert(small.scale() >= 0.25f);
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        const Run hard = simulate(controller, { 4.0f, 26.0f }, 20.0f);
        assert(hard.lowestScale < 1.0f);
        const float settled = controller.scale();
        const Run easy = simulate(controller, { 2.0f, 6.0f }, 60.0f);
        assert(controller.scale() == 1.0f);
        assert(easy.changes <= static_cast<int>((1.0f - settled) / DynamicResolution::kStep + 0.5f));
        assert(easy.lowestScale >= settled - 1.0e-6f);
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        float last = controller.scale();
        float sinceChange = 100.0f;
        for (int frame = 0; frame < 60 * 40; ++frame) {
            const float scale = controller.update(40.0f, 1.0f / 60.0f);
            sinceChange += 1.0f / 60.0f;
            if (scale != last) {
                assert(sinceChange >= DynamicResolution::kMinSecondsBetweenChanges - 0.02f);
                sinceChange = 0.0f;
                last = scale;
            }
        }
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        for (int frame = 0; frame < 600; ++frame)
            controller.update(frame == 300 ? 80.0f : 10.0f, 1.0f / 60.0f);
        assert(controller.scale() == 1.0f);
        for (int frame = 0; frame < 600; ++frame)
            controller.update(0.0f, 1.0f / 60.0f);
        assert(controller.scale() == 1.0f);
    }

    {
        DynamicResolution controller(1.0f, kTarget);
        simulate(controller, { 4.0f, 26.0f }, 20.0f);
        const float settled = controller.scale();
        for (int frame = 0; frame < 60 * 20; ++frame)
            controller.update(kTarget * 0.97f, 1.0f / 60.0f);
        assert(controller.scale() == settled);
    }

    std::cout << "Dynamic resolution smoke passed\n";
    return 0;
}

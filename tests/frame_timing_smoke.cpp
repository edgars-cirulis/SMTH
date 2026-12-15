#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/FrameTimingPolicy.hpp"

#include <cassert>
#include <cmath>
#include <iostream>
#include <limits>

int main()
{
    using Engine::Render::fpsFromFrameTimeMs;
    const auto near = [](float a, float b) { return std::abs(a - b) < 1.0e-3f; };

    assert(near(fpsFromFrameTimeMs(3.95f), 1000.0f / 3.95f));
    assert(near(fpsFromFrameTimeMs(1000.0f / 60.0f), 60.0f));
    assert(fpsFromFrameTimeMs(0.0f) == 0.0f);
    assert(fpsFromFrameTimeMs(-1.0f) == 0.0f);
    assert(fpsFromFrameTimeMs(std::numeric_limits<float>::infinity()) == 0.0f);
    assert(fpsFromFrameTimeMs(std::numeric_limits<float>::quiet_NaN()) == 0.0f);

    std::cout << "Frame timing smoke passed: 3.95 ms -> " << fpsFromFrameTimeMs(3.95f) << " FPS\n";
    return 0;
}

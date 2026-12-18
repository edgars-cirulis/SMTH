// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Atmosphere.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine::Render;

namespace {

bool near(float value, float expected, float tolerance)
{
    return std::abs(value - expected) <= tolerance;
}

}  // namespace

int main()
{
    // Noon: the sun is high, nothing in the sky is a star.
    const SkyState noon = skyAtHour(12.0f);
    assert(noon.atmosphere.sunDirection.y > 0.9f);
    assert(near(noon.light.intensity, 2.6f, 0.01f));
    assert(near(noon.atmosphere.dayAmount, 1.0f, 0.001f));
    assert(noon.atmosphere.starVisibility < 0.001f);
    assert(near(noon.atmosphere.twilight, 0.0f, 0.01f));

    // Midnight: the moon lights the world, dimly and from above, and the stars are out.
    const SkyState midnight = skyAtHour(0.0f);
    assert(midnight.atmosphere.sunDirection.y < -0.9f);
    assert(midnight.atmosphere.moonDirection.y > 0.9f);
    assert(near(midnight.atmosphere.dayAmount, 0.0f, 0.001f));
    assert(near(midnight.atmosphere.starVisibility, 1.0f, 0.001f));
    assert(midnight.light.intensity > 0.1f && midnight.light.intensity < 0.5f);
    assert(midnight.light.color.b > midnight.light.color.r);
    assert(midnight.atmosphere.ambientSky.g < noon.atmosphere.ambientSky.g * 0.3f);

    // Sunrise at 6 and sunset at 18 sit on opposite sides of the sky, with a
    // glow and almost no direct light.
    const SkyState sunrise = skyAtHour(6.0f);
    const SkyState sunset = skyAtHour(18.0f);
    assert(near(sunrise.atmosphere.sunDirection.y, 0.0f, 0.001f));
    assert(sunrise.atmosphere.sunDirection.x > 0.9f && sunset.atmosphere.sunDirection.x < -0.9f);
    assert(sunrise.atmosphere.twilight > 0.95f && sunset.atmosphere.twilight > 0.95f);
    assert(sunrise.light.intensity < 0.01f && sunset.light.intensity < 0.01f);
    assert(sunrise.atmosphere.horizon.r > sunrise.atmosphere.horizon.b);

    // The clock wraps around.
    const SkyState tomorrow = skyAtHour(24.0f + 9.5f);
    const SkyState yesterday = skyAtHour(9.5f - 24.0f);
    const SkyState today = skyAtHour(9.5f);
    assert(near(tomorrow.atmosphere.sunDirection.x, today.atmosphere.sunDirection.x, 1.0e-4f));
    assert(near(yesterday.atmosphere.sunDirection.y, today.atmosphere.sunDirection.y, 1.0e-4f));

    // Through the whole day: directions are unit vectors, shadows never come from
    // below the horizon, and the light only changes direction (sun to moon) while
    // it is too dim to see.
    SkyState previous = skyAtHour(0.0f);
    for (int step = 1; step <= 2400; ++step) {
        const SkyState state = skyAtHour(float(step) * 0.01f);
        assert(near(glm::length(state.light.direction), 1.0f, 1.0e-4f));
        assert(near(glm::length(state.atmosphere.sunDirection), 1.0f, 1.0e-4f));
        assert(state.light.direction.y >= 0.119f);
        assert(state.light.intensity >= 0.0f && state.light.intensity <= 2.6f + 1.0e-4f);
        assert(state.atmosphere.dayAmount >= 0.0f && state.atmosphere.dayAmount <= 1.0f);
        if (glm::dot(state.light.direction, previous.light.direction) < 0.99f)
            assert(state.light.intensity < 0.05f && previous.light.intensity < 0.05f);
        // No sudden jumps in the brightness of the sky.
        assert(glm::length(state.atmosphere.horizon - previous.atmosphere.horizon) < 0.03f);
        assert(std::abs(state.light.intensity - previous.light.intensity) < 0.15f);
        previous = state;
    }

    assert(underwaterFogColor(0.0f).g < underwaterFogColor(1.0f).g * 0.2f);

    std::cout << "Atmosphere smoke passed\n";
    return 0;
}

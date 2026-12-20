#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Atmosphere.hpp"
#include "engine/render/Weather.hpp"
#include "engine/voxel/Biomes.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine;
using namespace Engine::Render;

namespace {
float luminance(const glm::vec3& color)
{
    return glm::dot(color, glm::vec3(0.2126f, 0.7152f, 0.0722f));
}

float saturation(const glm::vec3& color)
{
    const float high = std::max({ color.r, color.g, color.b });
    const float low = std::min({ color.r, color.g, color.b });
    return high > 0.0f ? (high - low) / high : 0.0f;
}

void testFront()
{
    assert(stormAt(1234.5, 36u) == stormAt(1234.5, 36u));
    bool differs = false;
    for (double t = 400.0; t < 4000.0; t += 50.0)
        differs |= stormAt(t, 36u) != stormAt(t, 37u);
    assert(differs);

    for (double t = 0.0; t < 20.0; t += 1.0)
        assert(stormAt(t, 36u) < 0.05f);

    int stormy = 0;
    int clear = 0;
    int samples = 0;
    float previous = stormAt(0.0, 36u);
    float steepest = 0.0f;
    for (double t = 0.0; t < 4.0 * 3600.0; t += 1.0) {
        const float value = stormAt(t, 36u);
        assert(value >= 0.0f && value <= 1.0f);
        steepest = std::max(steepest, std::abs(value - previous));
        previous = value;
        if (t >= 300.0) {
            ++samples;
            stormy += value > 0.5f;
            clear += value < 0.02f;
        }
    }
    const float share = static_cast<float>(stormy) / static_cast<float>(samples);
    assert(share > 0.08f && share < 0.45f);
    assert(static_cast<float>(clear) / static_cast<float>(samples) > 0.3f);
    assert(steepest < 0.08f);
    std::cout << "front: storm " << share * 100.0f << "% of the time, clear "
              << 100.0f * static_cast<float>(clear) / static_cast<float>(samples) << "%, steepest change " << steepest << " a second\n";
}

void testClimate()
{
    const LocalWeather none = localWeather(0.0f, 0.1f, 0.2f);
    assert(none.rain == 0.0f && none.snow == 0.0f && none.overcast == 0.0f);

    const LocalWeather forest = localWeather(1.0f, 0.1f, 0.2f);
    assert(forest.rain > 0.95f && forest.snow == 0.0f && forest.overcast > 0.95f);

    const LocalWeather tundra = localWeather(1.0f, -0.6f, 0.1f);
    assert(tundra.snow > 0.95f && tundra.rain == 0.0f);

    const LocalWeather border = localWeather(1.0f, -0.45f, 0.1f);
    assert(border.rain > 0.0f && border.snow > 0.0f && std::abs(border.rain + border.snow - 1.0f) < 0.01f);

    const LocalWeather desert = localWeather(1.0f, 0.6f, -0.5f);
    assert(desert.rain == 0.0f && desert.snow == 0.0f && desert.overcast > 0.3f && desert.overcast < 0.6f);

    const LocalWeather early = localWeather(0.2f, 0.1f, 0.2f);
    assert(early.overcast > 0.15f && early.rain < 0.1f);
}

void testBiomes()
{
    using namespace Engine::Voxel;
    assert(precipitationOf(Biome::Desert) == Precipitation::None && precipitationOf(Biome::Badlands) == Precipitation::None);
    assert(precipitationOf(Biome::Savanna) == Precipitation::None);
    for (const Biome biome : { Biome::SnowyPlains, Biome::IceSpikes, Biome::SnowyTaiga, Biome::Grove, Biome::SnowySlopes,
                               Biome::JaggedPeaks, Biome::FrozenPeaks, Biome::FrozenOcean, Biome::FrozenRiver, Biome::SnowyBeach })
        assert(precipitationOf(biome) == Precipitation::Snow);
    for (const Biome biome : { Biome::Plains, Biome::Forest, Biome::Taiga, Biome::Jungle, Biome::Swamp, Biome::Ocean, Biome::River,
                               Biome::Meadow, Biome::WindsweptHills, Biome::Beach, Biome::StonyPeaks })
        assert(precipitationOf(biome) == Precipitation::Rain);
}

void testWeatherState()
{
    {
        Weather weather(36u, WeatherMode::Clear);
        for (int i = 0; i < 3000; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        const WeatherState& state = weather.state();
        assert(state.rain == 0.0f && state.snow == 0.0f && state.overcast < 0.001f && state.wetness == 0.0f);
    }
    {
        Weather weather(36u, WeatherMode::Storm);
        weather.update(0.1f, 0.1f, 0.2f);
        assert(weather.state().rain < 0.2f);
        for (int i = 0; i < 600; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        const WeatherState& state = weather.state();
        assert(state.rain > 0.95f && state.snow < 0.001f && state.overcast > 0.95f && state.wetness > 0.9f && state.snowCover == 0.0f);

        for (int i = 0; i < 300; ++i)
            weather.update(0.1f, 0.6f, -0.5f);
        assert(weather.state().rain < 0.01f && weather.state().overcast < 0.6f);
        const float damp = weather.state().wetness;
        assert(damp < 0.9f && damp > 0.0f);
        for (int i = 0; i < 6000; ++i)
            weather.update(0.1f, 0.6f, -0.5f);
        assert(weather.state().wetness == 0.0f);
    }
    {
        Weather weather(36u, WeatherMode::Storm);
        for (int i = 0; i < 1500; ++i)
            weather.update(0.1f, -0.6f, 0.1f);
        const WeatherState& state = weather.state();
        assert(state.snow > 0.95f && state.rain < 0.001f && state.snowCover > 0.95f && state.wetness == 0.0f);
        weather.setMode(WeatherMode::Clear);
        for (int i = 0; i < 400; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        assert(weather.state().snowCover == 0.0f);
    }
    {
        Weather weather(36u, WeatherMode::Auto);
        weather.update(1000.0f, 0.1f, 0.2f);
        assert(weather.front() < 0.05f);
        weather.cycleMode();
        assert(weather.mode() == WeatherMode::Clear);
        weather.cycleMode();
        assert(weather.mode() == WeatherMode::Storm);
        weather.cycleMode();
        assert(weather.mode() == WeatherMode::Auto);
    }
    {
        Weather weather(36u, WeatherMode::Auto);
        float most = 0.0f;
        for (int i = 0; i < 4 * 3600 * 2; ++i) {
            weather.update(0.5f, 0.1f, 0.2f);
            most = std::max(most, weather.state().rain);
        }
        assert(most > 0.9f);
    }
}

void testSky()
{
    const SkyState noon = skyAtHour(12.0f);

    SkyState grey = noon;
    applyWeather(grey, 1.0f, 0.0f);
    assert(grey.light.intensity < noon.light.intensity * 0.3f);
    assert(saturation(grey.atmosphere.horizon) < saturation(noon.atmosphere.horizon) * 0.4f);
    assert(luminance(grey.atmosphere.zenith) > luminance(noon.atmosphere.zenith));
    assert(luminance(grey.atmosphere.ambientSky) < luminance(noon.atmosphere.ambientSky));
    assert(grey.atmosphere.fogScale < 0.97f && grey.atmosphere.fogScale > 0.85f);

    SkyState rain = noon;
    applyWeather(rain, 1.0f, 1.0f);
    assert(rain.atmosphere.fogScale < grey.atmosphere.fogScale && rain.atmosphere.fogScale > 0.8f);
    const SkyState night = skyAtHour(0.0f);
    SkyState nightStorm = night;
    applyWeather(nightStorm, 1.0f, 1.0f);
    assert(night.atmosphere.starVisibility > 0.9f && nightStorm.atmosphere.starVisibility < 0.01f);

    SkyState same = noon;
    applyWeather(same, 0.0f, 0.0f);
    assert(same.atmosphere.fog == noon.atmosphere.fog && same.light.intensity == noon.light.intensity && same.atmosphere.fogScale == 1.0f);

    SkyState jungle = noon;
    applyHaze(jungle, 0.5f, 0.4f);
    assert(jungle.atmosphere.fogScale < 0.98f);
    assert(jungle.atmosphere.fog.g / jungle.atmosphere.fog.r > noon.atmosphere.fog.g / noon.atmosphere.fog.r);
    SkyState desert = noon;
    applyHaze(desert, 0.6f, -0.5f);
    assert(desert.atmosphere.fog.r / desert.atmosphere.fog.b > noon.atmosphere.fog.r / noon.atmosphere.fog.b * 1.15f);
    SkyState tundra = noon;
    applyHaze(tundra, -0.6f, 0.0f);
    assert(tundra.atmosphere.fog.b / tundra.atmosphere.fog.r > noon.atmosphere.fog.b / noon.atmosphere.fog.r);
    SkyState mild = noon;
    applyHaze(mild, 0.05f, -0.05f);
    assert(std::abs(mild.atmosphere.fogScale - 1.0f) < 0.05f);
    SkyState nightJungle = night;
    applyHaze(nightJungle, 0.5f, 0.4f);
    assert(std::abs(nightJungle.atmosphere.fog.g / nightJungle.atmosphere.fog.r - night.atmosphere.fog.g / night.atmosphere.fog.r) <
           std::abs(jungle.atmosphere.fog.g / jungle.atmosphere.fog.r - noon.atmosphere.fog.g / noon.atmosphere.fog.r) + 0.2f);
}
}

int main()
{
    testFront();
    testClimate();
    testBiomes();
    testWeatherState();
    testSky();
    std::cout << "weather_smoke passed\n";
    return 0;
}

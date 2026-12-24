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
#include <string>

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
        assert(weather.mode() == WeatherMode::Thunder);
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

void testWind()
{
    const WindState a = windAt(1234.5, 36u, 0.3f);
    const WindState b = windAt(1234.5, 36u, 0.3f);
    assert(a.directionX == b.directionX && a.speed == b.speed && a.gust == b.gust);

    float calmLow = 100.0f;
    float calmHigh = 0.0f;
    float stormLow = 100.0f;
    float stormHigh = 0.0f;
    float lowestAngle = 10.0f;
    float highestAngle = -10.0f;
    float calmStep = 0.0f;
    float stormStep = 0.0f;
    float turnStep = 0.0f;
    WindState calmBefore = windAt(0.0, 36u, 0.0f);
    WindState stormBefore = windAt(0.0, 36u, 1.0f);
    for (double t = 0.1; t < 2.0 * 3600.0; t += 0.1) {
        const WindState calm = windAt(t, 36u, 0.0f);
        const WindState storm = windAt(t, 36u, 1.0f);
        assert(std::abs(calm.directionX * calm.directionX + calm.directionZ * calm.directionZ - 1.0f) < 1e-4f);
        assert(calm.speed > 0.0f && storm.speed > 0.0f);
        calmLow = std::min(calmLow, calm.mean);
        calmHigh = std::max(calmHigh, calm.mean);
        stormLow = std::min(stormLow, storm.mean);
        stormHigh = std::max(stormHigh, storm.mean);
        calmStep = std::max(calmStep, std::abs(calm.speed - calmBefore.speed) / 0.1f);
        stormStep = std::max(stormStep, std::abs(storm.speed - stormBefore.speed) / 0.1f);
        const float angle = std::atan2(calm.directionZ, calm.directionX);
        const float before = std::atan2(calmBefore.directionZ, calmBefore.directionX);
        float change = std::abs(angle - before);
        change = std::min(change, 2.0f * 3.14159265f - change);
        turnStep = std::max(turnStep, change / 0.1f);
        calmBefore = calm;
        stormBefore = storm;
        if (static_cast<long long>(t * 10.0) % 600 == 0) {
            lowestAngle = std::min(lowestAngle, angle);
            highestAngle = std::max(highestAngle, angle);
        }
    }
    assert(calmLow >= 0.99f && calmHigh <= 3.9f && calmHigh > 2.5f);
    assert(stormLow >= 10.9f && stormHigh <= 14.0f && stormHigh > 13.0f);
    std::cout << "wind steps: calm " << calmStep << " storm " << stormStep << " m/s per s, turn " << turnStep << "\n";
    assert(calmStep < 1.0f && stormStep < 10.0f && turnStep < 0.05f);
    assert(highestAngle - lowestAngle > 1.0f);
    std::cout << "wind: calm " << calmLow << " to " << calmHigh << " m/s, storm " << stormLow << " to " << stormHigh
              << " m/s, fastest turn " << turnStep << " rad/s\n";

    assert(std::string(windSource(1.0f, 0.0f)) == "W" && std::string(windSource(-1.0f, 0.0f)) == "E");
    assert(std::string(windSource(0.0f, 1.0f)) == "N" && std::string(windSource(0.0f, -1.0f)) == "S");
    assert(std::string(windSource(0.7071f, 0.7071f)) == "NW" && std::string(windSource(-0.7071f, -0.7071f)) == "SE");
    assert(std::string(windSource(-0.7071f, 0.7071f)) == "NE" && std::string(windSource(0.7071f, -0.7071f)) == "SW");
    assert(std::string(windDescription(0.1f)) == "CALM" && std::string(windDescription(2.0f)) == "LIGHT BREEZE");
    assert(std::string(windDescription(12.0f)) == "STRONG WIND" && std::string(windDescription(30.0f)) == "STORM FORCE");
}

void testWindState()
{
    {
        Weather weather(36u, WeatherMode::Clear);
        float x = 0.0f;
        float z = 0.0f;
        for (int i = 0; i < 1000; ++i) {
            weather.update(0.1f, 0.1f, 0.2f);
            x = static_cast<float>(weather.state().cloudDriftX);
            z = static_cast<float>(weather.state().cloudDriftZ);
        }
        const float travelled = std::sqrt(x * x + z * z);
        assert(travelled > 100.0f * cloudSpeed(0.99f) * 0.5f && travelled < 100.0f * cloudSpeed(3.9f));
        assert(weather.state().airDriftX != 0.0 || weather.state().airDriftZ != 0.0);
    }
    {
        Weather still(36u, WeatherMode::Clear, 0.0f);
        for (int i = 0; i < 200; ++i)
            still.update(0.1f, 0.1f, 0.2f);
        assert(still.state().wind.speed == 0.0f && still.state().cloudDriftX == 0.0 && still.state().airDriftZ == 0.0);
        Weather normal(36u, WeatherMode::Clear, 1.0f);
        Weather doubled(36u, WeatherMode::Clear, 2.0f);
        normal.update(0.5f, 0.1f, 0.2f);
        doubled.update(0.5f, 0.1f, 0.2f);
        assert(std::abs(doubled.state().wind.mean - 2.0f * normal.state().wind.mean) < 1e-4f);
    }
    {
        Weather weather(36u, WeatherMode::Clear);
        for (int i = 0; i < 300; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        const float calm = weather.state().wind.mean;
        weather.setMode(WeatherMode::Storm);
        for (int i = 0; i < 600; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        assert(weather.state().wind.mean > calm + 7.0f);
    }
}

void testThunder()
{
    int electric = 0;
    int samples = 0;
    for (double t = 0.0; t < 4.0 * 3600.0; t += 5.0) {
        const float level = electricAt(t, 36u);
        assert(level >= 0.0f && level <= 1.0f);
        ++samples;
        electric += level > 0.5f;
    }
    const float share = static_cast<float>(electric) / static_cast<float>(samples);
    assert(share > 0.2f && share < 0.7f);
    assert(electricAt(777.0, 36u) == electricAt(777.0, 36u));

    assert(localWeather(1.0f, 0.1f, 0.2f, 1.0f).thunder > 0.95f);
    assert(localWeather(1.0f, 0.1f, 0.2f, 0.0f).thunder == 0.0f && localWeather(1.0f, 0.1f, 0.2f).thunder == 0.0f);
    assert(localWeather(1.0f, -0.6f, 0.1f, 1.0f).thunder == 0.0f);
    assert(localWeather(1.0f, 0.6f, -0.5f, 1.0f).thunder == 0.0f);
    assert(localWeather(0.3f, 0.1f, 0.2f, 1.0f).thunder < 0.01f);

    {
        Weather weather(36u, WeatherMode::Thunder);
        for (int i = 0; i < 6000; ++i)
            weather.update(0.1f, 0.1f, 0.2f, { 100.0, 70.0, -50.0 });
        const WeatherState& state = weather.state();
        assert(state.thunder > 0.95f && state.rain > 0.95f && state.overcast > 0.95f);
        assert(weather.strikeCount() > 60u && weather.strikeCount() < 300u);
        assert(state.flash >= 0.0f && state.flash <= 1.0f);
    }
    for (const WeatherMode mode : { WeatherMode::Clear, WeatherMode::Storm }) {
        Weather weather(36u, mode);
        for (int i = 0; i < 6000; ++i)
            weather.update(0.1f, 0.1f, 0.2f);
        assert(weather.strikeCount() == 0u && weather.state().thunder == 0.0f && weather.state().flash == 0.0f);
    }
    {
        Weather weather(36u, WeatherMode::Thunder);
        for (int i = 0; i < 3000; ++i)
            weather.update(0.1f, -0.6f, 0.1f);
        assert(weather.strikeCount() == 0u && weather.state().snow > 0.9f);
    }
    {
        Weather weather(36u, WeatherMode::Thunder);
        for (int i = 0; i < 3000; ++i)
            weather.update(0.1f, 0.6f, -0.5f);
        assert(weather.strikeCount() == 0u);
    }
    {
        Weather weather(36u, WeatherMode::Auto);
        float most = 0.0f;
        for (int i = 0; i < 4 * 3600 * 2; ++i) {
            weather.update(0.5f, 0.1f, 0.2f);
            most = std::max(most, weather.state().thunder);
        }
        assert(most > 0.8f && weather.strikeCount() > 0u);
        std::cout << "thunder: " << electric * 100 / samples << "% of the time electric, " << weather.strikeCount()
                  << " strikes in four hours\n";
    }
}

void testLightning()
{
    for (std::uint32_t seed = 1; seed < 200; ++seed) {
        assert(strikeFlash(0.0f, seed) == 0.0f);
        float peak = 0.0f;
        float boltPeak = 0.0f;
        for (float age = 0.0f; age <= kStrikeSeconds; age += 0.004f) {
            const float flash = strikeFlash(age, seed);
            const float bolt = strikeBolt(age, seed);
            const float glow = strikeGlow(age, seed);
            assert(flash >= 0.0f && flash <= 1.0f && bolt >= 0.0f && bolt <= 1.0f && glow >= 0.0f && glow <= 1.0f);
            peak = std::max(peak, flash);
            boltPeak = std::max(boltPeak, bolt);
            if (age > 0.75f)
                assert(bolt < 0.06f);
        }
        assert(peak > 0.85f && boltPeak > 0.85f);
        assert(strikeFlash(kStrikeSeconds, seed) < 0.02f && strikeGlow(kStrikeSeconds, seed) < 0.05f);
    }
    assert(strikeReach(50.0f) > strikeReach(300.0f) && strikeReach(300.0f) > strikeReach(1000.0f));
    assert(strikeReach(0.0f) <= 1.0f && strikeReach(5000.0f) >= 0.22f);

    assert(strikeRate(0.05f) == 0.0f && strikeRate(0.2f) > 0.0f);
    assert(strikeRate(1.0f) > strikeRate(0.5f) && strikeRate(0.5f) > strikeRate(0.2f) && strikeRate(3.0f) == strikeRate(1.0f));

    {
        Lightning storm(99u);
        const Observer where{ 100.0, 70.0, -50.0 };
        int busy = 0;
        int dark = 0;
        float peak = 0.0f;
        std::uint32_t seenBefore = 0;
        for (int i = 0; i < 12000; ++i) {
            storm.update(0.05f, 1.0f, where);
            std::size_t active = 0;
            for (const Strike& strike : storm.strikes()) {
                if (!strike.active)
                    continue;
                ++active;
                assert(strike.distance >= 70.0f && strike.distance <= 1180.0f);
                const double dx = strike.x - where.x;
                const double dz = strike.z - where.z;
                assert(std::abs(std::sqrt(dx * dx + dz * dz) - double(strike.distance)) < 0.01);
                assert(std::abs(strike.groundY - 68.4f) < 1e-3f && strike.age <= kStrikeSeconds + 0.06f);
            }
            assert(active <= kStrikeSlots);
            assert(storm.flash() >= 0.0f && storm.flash() <= 1.0f);
            peak = std::max(peak, storm.flash());
            busy += storm.flash() > 0.3f;
            dark += storm.flash() < 0.02f;
            seenBefore = storm.strikeCount();
        }
        assert(seenBefore > 60u && seenBefore < 300u);
        assert(peak > 0.6f && dark > 6000 && busy > 100);
        std::cout << "lightning: " << seenBefore << " strikes in ten minutes, brightest flash " << peak << "\n";

        Lightning again(99u);
        Lightning other(100u);
        float same = 0.0f;
        float different = 0.0f;
        Lightning twin(99u);
        for (int i = 0; i < 4000; ++i) {
            again.update(0.05f, 1.0f, where);
            twin.update(0.05f, 1.0f, where);
            other.update(0.05f, 1.0f, where);
            same += std::abs(again.flash() - twin.flash());
            different += std::abs(again.flash() - other.flash());
        }
        assert(same == 0.0f && different > 0.5f);
    }
    {
        Lightning quiet(5u);
        for (int i = 0; i < 20000; ++i)
            quiet.update(0.05f, 0.05f, {});
        assert(quiet.strikeCount() == 0u && quiet.flash() == 0.0f);
        Lightning mild(5u);
        for (int i = 0; i < 20000; ++i)
            mild.update(0.05f, 0.25f, {});
        Lightning heavy(5u);
        for (int i = 0; i < 20000; ++i)
            heavy.update(0.05f, 1.0f, {});
        assert(mild.strikeCount() > 3u && heavy.strikeCount() > 3u * mild.strikeCount());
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

    SkyState gloom = noon;
    applyWeather(gloom, 1.0f, 1.0f);
    SkyState dark = gloom;
    applyThunder(dark, 1.0f);
    assert(luminance(dark.atmosphere.horizon) < luminance(gloom.atmosphere.horizon) * 0.75f);
    assert(dark.light.intensity < gloom.light.intensity && dark.atmosphere.ambientSky.r < gloom.atmosphere.ambientSky.r);
    SkyState untouched = gloom;
    applyThunder(untouched, 0.0f);
    assert(untouched.atmosphere.horizon == gloom.atmosphere.horizon && untouched.light.intensity == gloom.light.intensity);

    SkyState lit = night;
    applyLightning(lit, 1.0f);
    assert(luminance(lit.atmosphere.ambientSky) > luminance(night.atmosphere.ambientSky) * 4.0f);
    assert(luminance(lit.atmosphere.horizon) > luminance(night.atmosphere.horizon) * 10.0f && lit.atmosphere.starVisibility < 0.01f);
    assert(lit.atmosphere.zenith.b > lit.atmosphere.zenith.r);
    SkyState quiet = night;
    applyLightning(quiet, 0.0f);
    assert(quiet.atmosphere.ambientSky == night.atmosphere.ambientSky &&
           quiet.atmosphere.starVisibility == night.atmosphere.starVisibility);
    SkyState half = night;
    applyLightning(half, 0.5f);
    assert(luminance(half.atmosphere.ambientSky) < luminance(lit.atmosphere.ambientSky) &&
           luminance(half.atmosphere.ambientSky) > luminance(night.atmosphere.ambientSky));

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
    testWind();
    testWindState();
    testThunder();
    testLightning();
    testSky();
    std::cout << "weather_smoke passed\n";
    return 0;
}

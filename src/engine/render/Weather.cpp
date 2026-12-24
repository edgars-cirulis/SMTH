#include "Weather.hpp"

#include "WeatherMath.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
namespace {
using Detail::phase;
using Detail::smoothstep;

float approach(float seconds, float lag) noexcept
{
    return 1.0f - std::exp(-seconds / lag);
}

constexpr double kFirstCalmSeconds = 180.0;
constexpr float kNaturalPace = 3.0f;
}

float stormAt(double seconds, std::uint32_t seed) noexcept
{
    constexpr double kTwoPi = 2.0 * std::numbers::pi;
    const double slow = std::sin(kTwoPi * seconds / 660.0 + phase(seed, 1));
    const double middle = std::sin(kTwoPi * seconds / 258.0 + phase(seed, 2));
    const double fast = std::sin(kTwoPi * seconds / 97.0 + phase(seed, 3));
    const float front = static_cast<float>(0.5 + 0.5 * (0.60 * slow + 0.28 * middle + 0.12 * fast));
    const float calm = smoothstep(0.0f, 1.0f, static_cast<float>(std::min(seconds / kFirstCalmSeconds, 1.0)));
    return smoothstep(0.62f, 0.84f, front) * calm;
}

float showerAt(double seconds, std::uint32_t seed) noexcept
{
    constexpr double kTwoPi = 2.0 * std::numbers::pi;
    const double slow = std::sin(kTwoPi * seconds / 74.0 + phase(seed, 7));
    const double fast = std::sin(kTwoPi * seconds / 23.0 + phase(seed, 8));
    return static_cast<float>(0.74 + 0.26 * (0.7 * slow + 0.3 * fast));
}

float electricAt(double seconds, std::uint32_t seed) noexcept
{
    constexpr double kTwoPi = 2.0 * std::numbers::pi;
    const double slow = std::sin(kTwoPi * seconds / 1130.0 + phase(seed, 4));
    const double middle = std::sin(kTwoPi * seconds / 377.0 + phase(seed, 5));
    const double fast = std::sin(kTwoPi * seconds / 131.0 + phase(seed, 6));
    const float level = static_cast<float>(0.5 + 0.5 * (0.60 * slow + 0.30 * middle + 0.10 * fast));
    return smoothstep(0.45f, 0.65f, level);
}

float cloudSpeed(float meanWind) noexcept
{
    return 1.5f + 1.2f * meanWind;
}

LocalWeather localWeather(float storm, float temperature, float humidity, float electric) noexcept
{
    const float moist = smoothstep(-0.34f, -0.12f, humidity);
    const float snowShare = 1.0f - smoothstep(-0.52f, -0.38f, temperature);
    const float fall = smoothstep(0.30f, 0.80f, storm) * moist;
    LocalWeather local;
    local.rain = fall * (1.0f - snowShare);
    local.snow = fall * snowShare;
    local.overcast = smoothstep(0.0f, 0.60f, storm) * (0.45f + 0.55f * moist);
    local.thunder = std::clamp(electric, 0.0f, 1.0f) * smoothstep(0.55f, 0.85f, storm) * local.rain;
    return local;
}

void Weather::cycleMode() noexcept
{
    switch (weatherMode) {
        case WeatherMode::Auto:
            weatherMode = WeatherMode::Clear;
            break;
        case WeatherMode::Clear:
            weatherMode = WeatherMode::Storm;
            break;
        case WeatherMode::Storm:
            weatherMode = WeatherMode::Thunder;
            break;
        case WeatherMode::Thunder:
            weatherMode = WeatherMode::Auto;
            break;
    }
}

void Weather::update(float seconds, float temperature, float humidity, const Observer& observer) noexcept
{
    seconds = std::clamp(seconds, 0.0f, 1.0f);
    clock += seconds;

    float target = 0.0f;
    float electric = 0.0f;
    switch (weatherMode) {
        case WeatherMode::Auto:
            target = stormAt(clock, seed);
            electric = electricAt(clock, seed);
            break;
        case WeatherMode::Clear:
            target = 0.0f;
            break;
        case WeatherMode::Storm:
            target = 1.0f;
            break;
        case WeatherMode::Thunder:
            target = 1.0f;
            electric = 1.0f;
            break;
    }
    const bool natural = weatherMode == WeatherMode::Auto;
    const float pace = natural ? kNaturalPace : 1.0f;
    storm += (target - storm) * approach(seconds, 4.0f * pace);

    LocalWeather local = localWeather(storm, temperature, humidity, electric);
    if (natural) {
        const float shower = showerAt(clock, seed);
        local.rain *= shower;
        local.snow *= shower;
    }
    const float quick = approach(seconds, 3.0f * pace);
    current.rain += (local.rain - current.rain) * quick;
    current.snow += (local.snow - current.snow) * quick;
    current.overcast += (local.overcast - current.overcast) * approach(seconds, 6.0f * pace);
    current.thunder += (local.thunder - current.thunder) * approach(seconds, 5.0f * pace);

    const WindState air = windAt(clock, seed, storm);
    current.wind = { air.directionX, air.directionZ, air.mean * windScale, air.speed * windScale, air.gust };
    const double drift = static_cast<double>(seconds);
    const double cloud = static_cast<double>(cloudSpeed(air.mean) * windScale);
    current.cloudDriftX += static_cast<double>(air.directionX) * cloud * drift;
    current.cloudDriftZ += static_cast<double>(air.directionZ) * cloud * drift;
    current.airDriftX += static_cast<double>(air.directionX * current.wind.speed) * drift;
    current.airDriftZ += static_cast<double>(air.directionZ * current.wind.speed) * drift;

    lightning.update(seconds, current.thunder, observer);
    current.flash = lightning.flash();
    current.strikes = lightning.strikes();

    const float moist = smoothstep(-0.34f, -0.12f, humidity);
    if (current.rain > 0.05f)
        current.wetness += current.rain * seconds / 25.0f;
    else
        current.wetness -= seconds / 150.0f * (1.0f + 2.0f * (1.0f - moist));
    current.wetness = std::clamp(current.wetness, 0.0f, 1.0f);

    if (current.snow > 0.05f)
        current.snowCover += current.snow * seconds / 60.0f;
    else
        current.snowCover -= seconds / 240.0f;
    current.snowCover -= current.rain * seconds / 20.0f;
    if (temperature > -0.30f)
        current.snowCover -= seconds / 20.0f;
    current.snowCover = std::clamp(current.snowCover, 0.0f, 1.0f);
}
}

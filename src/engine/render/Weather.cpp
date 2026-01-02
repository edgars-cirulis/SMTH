#include "Weather.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
namespace {
float smoothstep(float edge0, float edge1, float x) noexcept
{
    const float t = std::clamp((x - edge0) / (edge1 - edge0), 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float approach(float seconds, float lag) noexcept
{
    return 1.0f - std::exp(-seconds / lag);
}

float phase(std::uint32_t seed, std::uint32_t wave) noexcept
{
    std::uint32_t h = seed * 0x9e3779b1u + wave * 0x85ebca6bu;
    h ^= h >> 15;
    h *= 0x2c1b3c6du;
    h ^= h >> 12;
    h *= 0x297a2d39u;
    h ^= h >> 15;
    return static_cast<float>(h & 0xffffffu) / 16777216.0f * 2.0f * std::numbers::pi_v<float>;
}

constexpr double kFirstCalmSeconds = 180.0;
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

LocalWeather localWeather(float storm, float temperature, float humidity) noexcept
{
    const float moist = smoothstep(-0.34f, -0.12f, humidity);
    const float snowShare = 1.0f - smoothstep(-0.52f, -0.38f, temperature);
    const float fall = smoothstep(0.15f, 0.55f, storm) * moist;
    LocalWeather local;
    local.rain = fall * (1.0f - snowShare);
    local.snow = fall * snowShare;
    local.overcast = storm * (0.45f + 0.55f * moist);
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
            weatherMode = WeatherMode::Auto;
            break;
    }
}

void Weather::update(float seconds, float temperature, float humidity) noexcept
{
    seconds = std::clamp(seconds, 0.0f, 1.0f);
    clock += seconds;

    float target = 0.0f;
    switch (weatherMode) {
        case WeatherMode::Auto:
            target = stormAt(clock, seed);
            break;
        case WeatherMode::Clear:
            target = 0.0f;
            break;
        case WeatherMode::Storm:
            target = 1.0f;
            break;
    }
    storm += (target - storm) * approach(seconds, 4.0f);

    const LocalWeather local = localWeather(storm, temperature, humidity);
    const float quick = approach(seconds, 3.0f);
    current.rain += (local.rain - current.rain) * quick;
    current.snow += (local.snow - current.snow) * quick;
    current.overcast += (local.overcast - current.overcast) * approach(seconds, 6.0f);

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

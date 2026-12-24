#include "Wind.hpp"

#include "WeatherMath.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Engine::Render {
WindState windAt(double seconds, std::uint32_t seed, float storm) noexcept
{
    using Detail::phase;
    constexpr double kTwoPi = 2.0 * std::numbers::pi;
    const auto wave = [&](double period, std::uint32_t salt) {
        return static_cast<float>(std::sin(kTwoPi * seconds / period + phase(seed, salt)));
    };

    const float calm = std::clamp(storm, 0.0f, 1.0f);
    const float turn =
        phase(seed, 11) + 0.90f * wave(2100.0, 12) + 0.45f * wave(610.0, 13) + 0.20f * wave(173.0, 14) + calm * 0.50f * wave(290.0, 15);

    const float breeze = 0.5f + 0.5f * wave(460.0, 16);
    const float mean = 1.0f + 2.8f * breeze * std::sqrt(breeze) + 10.0f * calm;

    const float shape = 0.50f * wave(6.3, 17) + 0.30f * wave(2.9, 18) + 0.20f * wave(14.1, 19);
    const float amount = 0.12f + 0.40f * calm;

    WindState wind;
    wind.directionX = std::cos(turn);
    wind.directionZ = std::sin(turn);
    wind.mean = mean;
    wind.gust = shape * amount;
    wind.speed = mean * (1.0f + wind.gust);
    return wind;
}

const char* windSource(float directionX, float directionZ) noexcept
{
    constexpr const char* kPoints[8] = { "N", "NE", "E", "SE", "S", "SW", "W", "NW" };
    const float east = -directionX;
    const float north = directionZ;
    float bearing = std::atan2(east, north) * (180.0f / std::numbers::pi_v<float>);
    if (bearing < 0.0f)
        bearing += 360.0f;
    const int index = static_cast<int>(std::floor((bearing + 22.5f) / 45.0f)) % 8;
    return kPoints[index];
}

const char* windDescription(float speed) noexcept
{
    if (speed < 0.5f)
        return "CALM";
    if (speed < 3.4f)
        return "LIGHT BREEZE";
    if (speed < 8.0f)
        return "BREEZE";
    if (speed < 13.9f)
        return "STRONG WIND";
    if (speed < 20.8f)
        return "GALE";
    return "STORM FORCE";
}
}

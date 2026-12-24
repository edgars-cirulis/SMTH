#pragma once

#include "Lightning.hpp"
#include "Wind.hpp"
#include "engine/core/Settings.hpp"

#include <array>
#include <cstdint>

namespace Engine::Render {
struct WeatherState {
    float rain = 0.0f;
    float snow = 0.0f;
    float overcast = 0.0f;
    float wetness = 0.0f;
    float snowCover = 0.0f;
    float thunder = 0.0f;

    WindState wind;
    double cloudDriftX = 0.0;
    double cloudDriftZ = 0.0;
    double airDriftX = 0.0;
    double airDriftZ = 0.0;

    float flash = 0.0f;
    std::array<Strike, kStrikeSlots> strikes{};

    float precipitation() const noexcept { return rain > snow ? rain : snow; }
};

struct LocalWeather {
    float rain = 0.0f;
    float snow = 0.0f;
    float overcast = 0.0f;
    float thunder = 0.0f;
};

LocalWeather localWeather(float storm, float temperature, float humidity, float electric = 0.0f) noexcept;

float stormAt(double seconds, std::uint32_t seed) noexcept;

float showerAt(double seconds, std::uint32_t seed) noexcept;
float electricAt(double seconds, std::uint32_t seed) noexcept;

float cloudSpeed(float meanWind) noexcept;

class Weather {
   public:
    explicit Weather(std::uint32_t seed, WeatherMode mode = WeatherMode::Auto, float windScale = 1.0f)
        : seed(seed), weatherMode(mode), windScale(windScale), lightning(seed ^ 0x6c8e9cf5u)
    {}

    WeatherMode mode() const noexcept { return weatherMode; }
    void setMode(WeatherMode mode) noexcept { weatherMode = mode; }
    void cycleMode() noexcept;

    void update(float seconds, float temperature, float humidity, const Observer& observer = {}) noexcept;

    const WeatherState& state() const noexcept { return current; }
    float front() const noexcept { return storm; }
    std::uint32_t strikeCount() const noexcept { return lightning.strikeCount(); }

   private:
    std::uint32_t seed;
    WeatherMode weatherMode;
    float windScale;
    Lightning lightning;
    double clock = 0.0;
    float storm = 0.0f;
    WeatherState current;
};
}

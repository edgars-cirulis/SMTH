#pragma once

#include "engine/core/Settings.hpp"

#include <cstdint>

namespace Engine::Render {
struct WeatherState {
    float rain = 0.0f;
    float snow = 0.0f;
    float overcast = 0.0f;
    float wetness = 0.0f;
    float snowCover = 0.0f;

    float precipitation() const noexcept { return rain > snow ? rain : snow; }
};

struct LocalWeather {
    float rain = 0.0f;
    float snow = 0.0f;
    float overcast = 0.0f;
};

LocalWeather localWeather(float storm, float temperature, float humidity) noexcept;

float stormAt(double seconds, std::uint32_t seed) noexcept;

class Weather {
   public:
    explicit Weather(std::uint32_t seed, WeatherMode mode = WeatherMode::Auto) : seed(seed), weatherMode(mode) {}

    WeatherMode mode() const noexcept { return weatherMode; }
    void setMode(WeatherMode mode) noexcept { weatherMode = mode; }
    void cycleMode() noexcept;

    void update(float seconds, float temperature, float humidity) noexcept;

    const WeatherState& state() const noexcept { return current; }
    float front() const noexcept { return storm; }

   private:
    std::uint32_t seed;
    WeatherMode weatherMode;
    double clock = 0.0;
    float storm = 0.0f;
    WeatherState current;
};
}

#pragma once

#include "RenderScene.hpp"

#include <glm/glm.hpp>

namespace Engine::Render {
inline constexpr float kHoursPerDay = 24.0f;

struct SkyState {
    Sun light;
    Atmosphere atmosphere;
};

SkyState skyAtHour(float hours);

void applyHaze(SkyState& sky, float temperature, float humidity);

void applyWeather(SkyState& sky, float overcast, float precipitation);

glm::vec3 underwaterFogColor(float dayAmount);
}

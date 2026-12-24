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

void applyThunder(SkyState& sky, float thunder);

void applyLightning(SkyState& sky, float flash);

glm::vec3 underwaterFogColor(float dayAmount);

struct FogRange {
    float start = 0.0f;
    float end = 0.0f;
};

FogRange terrainFogRange(float renderDistanceBlocks, float thinning);
}

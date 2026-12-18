#pragma once

#include "RenderScene.hpp"

#include <glm/glm.hpp>

namespace Engine::Render {

inline constexpr float kHoursPerDay = 24.0f;

struct SkyState {
    Sun light;  // The sun by day, the moon by night; this is what casts shadows.
    Atmosphere atmosphere;
};

// `hours` is the time of day: 6 sunrise, 12 noon, 18 sunset, 0 midnight.
// Values outside [0, 24) wrap around.
SkyState skyAtHour(float hours);

// Fog inside water. Dimmer at night.
glm::vec3 underwaterFogColor(float dayAmount);

}  // namespace Engine::Render

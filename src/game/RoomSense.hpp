#pragma once

#include "engine/voxel/VoxelWorld.hpp"

#include <glm/glm.hpp>

namespace Game {
struct Room {
    float enclosure = 0.0f;
    float size = 24.0f;
    float hardness = 1.0f;
    float openSky = 1.0f;
    float cover = 0.0f;

    float weatherThroughRoof() const noexcept;
    float echo() const noexcept;
    float echoSeconds() const noexcept;
};

Room senseRoom(Engine::Voxel::BlockView& blocks, const glm::dvec3& ears);
Room blend(const Room& from, const Room& to, float amount);
}

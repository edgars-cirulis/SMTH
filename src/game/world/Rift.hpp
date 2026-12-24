#pragma once

#include "engine/render/ShaderInterface.hpp"
#include "game/BlockLight.hpp"

#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

namespace Game {
struct Rift {
    enum class Stage : std::uint8_t { Closed, Waiting, Fighting, Collapsing };

    Stage stage = Stage::Closed;
    glm::dvec3 place{ 0.0 };
    float age = 0.0f;
    float pause = 0.0f;
    int wave = 0;
    int waves = 3;
    int left = 0;

    bool open() const noexcept { return stage != Stage::Closed; }
    bool dangerous() const noexcept { return stage == Stage::Fighting; }
    void append(std::vector<Engine::Render::AvatarInstance>& out, const glm::dvec3& origin, float seconds) const;
};
}

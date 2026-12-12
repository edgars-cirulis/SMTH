#pragma once

#include "Entity.hpp"

#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>

#include <cstdint>

namespace Engine {

struct TransformComponent {
    glm::vec3 position{ 0.0f };
    glm::quat rotation{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 scale{ 1.0f };
    Entity parent{};
    glm::mat4 worldMatrix{ 1.0f };
};

// A renderer-facing component. Resource IDs are owned/resolved by the asset/render systems.
struct MeshRendererComponent {
    std::uint32_t meshId = 0;
    std::uint32_t materialId = 0;
    glm::vec4 baseColorFactor{ 1.0f };
    glm::vec2 metallicRoughnessFactor{ 1.0f, 1.0f };
    bool visible = true;
};

}  // namespace Engine

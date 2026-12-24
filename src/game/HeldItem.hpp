#pragma once

#include "Debris.hpp"
#include "Player.hpp"
#include "engine/render/Lamps.hpp"

#include <optional>
#include <vector>

namespace Game {
class HeldItem {
   public:
    void update(float seconds, Engine::Voxel::BlockId selected);
    void append(std::vector<Engine::Render::AvatarInstance>& out,
                const Pose& eye,
                const glm::dvec3& origin,
                float swing,
                const glm::vec2& sway,
                BlockLight light) const;
    std::optional<Engine::Render::Lamp> lamp(const Pose& eye, const glm::dvec3& origin, float swing, const glm::vec2& sway) const;

   private:
    struct Placement {
        glm::vec3 centre{ 0.0f };
        glm::quat turn{ 1.0f, 0.0f, 0.0f, 0.0f };
    };

    Placement place(const Pose& eye, const glm::dvec3& origin, float swing, const glm::vec2& sway) const;

    Engine::Voxel::BlockId shown = Engine::Voxel::Air;
    float raised = 0.0f;
};
}

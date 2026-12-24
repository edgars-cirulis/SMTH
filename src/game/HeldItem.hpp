#pragma once

#include "Debris.hpp"
#include "Player.hpp"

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

   private:
    Engine::Voxel::BlockId shown = Engine::Voxel::Air;
    float raised = 0.0f;
};
}

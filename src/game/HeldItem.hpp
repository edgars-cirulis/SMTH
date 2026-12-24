#pragma once

#include "Player.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/render/Lamps.hpp"
#include "items/ItemModels.hpp"

#include <optional>
#include <vector>

namespace Game {
struct HandMotion {
    float swing = 0.0f;
    glm::vec2 sway{ 0.0f };
    float eating = 0.0f;
    float drawing = 0.0f;
    float seconds = 0.0f;
    float spread = 1.0f;
};

class HeldItem {
   public:
    void update(float seconds, ItemId selected);
    void append(std::vector<Engine::Render::AvatarInstance>& out,
                const Pose& eye,
                const glm::dvec3& origin,
                const HandMotion& motion,
                BlockLight light) const;
    void appendInHand(std::vector<Engine::Render::AvatarInstance>& out, const Engine::Render::AvatarInstance& hand, BlockLight light) const;
    std::optional<Engine::Render::Lamp> lamp(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const;

   private:
    ItemPlacement place(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const;

    ItemId shown = kNoItem;
    float raised = 0.0f;
};
}

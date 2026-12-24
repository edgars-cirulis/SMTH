#pragma once

#include "Hands.hpp"
#include "Player.hpp"
#include "SwingStyle.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/render/Lamps.hpp"
#include "items/ItemModels.hpp"

#include <optional>
#include <vector>

namespace Game {
struct HandMotion {
    SwingStyle style = SwingStyle::Chop;
    float swing = 0.0f;
    float charge = 0.0f;
    float guard = 0.0f;
    float sprint = 0.0f;
    float landing = 0.0f;
    glm::vec2 stride{ 0.0f };
    glm::vec2 lag{ 0.0f };
    float eating = 0.0f;
    float drawing = 0.0f;
    float seconds = 0.0f;
    float spread = 1.0f;
};

class HeldItem {
   public:
    void update(float seconds, ItemId selected, ItemId shieldWanted = kNoItem);
    void append(std::vector<Engine::Render::AvatarInstance>& out,
                const Pose& eye,
                const glm::dvec3& origin,
                const HandMotion& motion,
                BlockLight light) const;
    void appendInHand(std::vector<Engine::Render::AvatarInstance>& out, const Engine::Render::AvatarInstance& hand, BlockLight light) const;
    void appendShield(std::vector<Engine::Render::AvatarInstance>& out,
                      const Engine::Render::AvatarInstance& forearm,
                      BlockLight light) const;
    std::optional<Engine::Render::Lamp> lamp(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const;

   private:
    struct Slot {
        ItemId shown = kNoItem;
        float raised = 0.0f;

        void update(float seconds, ItemId wanted);
    };

    struct Hold {
        ItemPlacement item;
        Arm right;
        std::optional<Arm> left;
    };

    Hold hold(const HandMotion& motion) const;
    void appendBow(std::vector<Engine::Render::AvatarInstance>& out,
                   const ItemPlacement& placed,
                   const HandMotion& motion,
                   BlockLight light) const;

    Slot main;
    Slot shield;
};
}

#pragma once

#include "MobKinds.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "game/items/ItemModels.hpp"

#include <glm/glm.hpp>
#include <vector>

namespace Game {
struct MobPose {
    float heading = 0.0f;
    float headYaw = 0.0f;
    float headPitch = 0.0f;
    float walkPhase = 0.0f;
    float walkAmount = 0.0f;
    float attack = 0.0f;
    float graze = 0.0f;
    float alert = 0.0f;
    float death = 0.0f;
    float scale = 1.0f;
    float time = 0.0f;
    float fluff = 1.0f;
    bool airborne = false;
    bool collar = false;
};

void appendMob(std::vector<Engine::Render::AvatarInstance>& out,
               MobKind kind,
               const MobPose& pose,
               const glm::vec3& feet,
               BlockLight light,
               std::uint32_t tint);
std::size_t mobPartCount(MobKind kind);
}

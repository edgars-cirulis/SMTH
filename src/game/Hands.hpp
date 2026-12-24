#pragma once

#include "BlockLight.hpp"
#include "engine/render/ShaderInterface.hpp"
#include "items/ItemModels.hpp"

#include <array>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace Game {
struct Fingers {
    std::array<float, 4> curl{ 0.4f, 0.4f, 0.4f, 0.4f };
    float spread = 0.05f;
    float thumbOut = 0.75f;
    float thumbCurl = 0.35f;
    float thumbDown = 0.25f;
};

Fingers blend(const Fingers& from, const Fingers& to, float share) noexcept;

inline constexpr Fingers kRelaxedHand{ .curl = { 0.34f, 0.44f, 0.54f, 0.66f }, .spread = 0.05f, .thumbOut = 0.62f, .thumbCurl = 0.30f };
inline constexpr Fingers kFist{ .curl = { 1.42f, 1.46f, 1.50f, 1.54f },
                                .spread = 0.0f,
                                .thumbOut = 0.36f,
                                .thumbCurl = 0.85f,
                                .thumbDown = 0.80f };
inline constexpr Fingers kGripping{ .curl = { 1.12f, 1.16f, 1.20f, 1.26f },
                                    .spread = 0.01f,
                                    .thumbOut = 0.34f,
                                    .thumbCurl = 0.62f,
                                    .thumbDown = 0.98f };
inline constexpr Fingers kCradling{ .curl = { 0.42f, 0.40f, 0.44f, 0.52f },
                                    .spread = 0.10f,
                                    .thumbOut = 1.05f,
                                    .thumbCurl = 0.30f,
                                    .thumbDown = 0.30f };
inline constexpr Fingers kPinching{ .curl = { 0.82f, 0.90f, 1.05f, 1.20f },
                                    .spread = 0.02f,
                                    .thumbOut = 0.42f,
                                    .thumbCurl = 0.34f,
                                    .thumbDown = 0.86f };

struct Arm {
    glm::vec3 wrist{ 0.0f };
    glm::quat hand{ 1.0f, 0.0f, 0.0f, 0.0f };
    glm::vec3 elbow{ 0.0f };
    Fingers fingers;
    bool left = false;
};

inline constexpr float kArmSize = 0.116f;
inline constexpr glm::vec3 kPalmGrip{ -0.2f, -2.9f, -6.4f };

void appendArm(std::vector<Engine::Render::AvatarInstance>& out, const Arm& arm, const ItemPlacement& view, BlockLight light);
}

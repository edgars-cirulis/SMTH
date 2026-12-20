#pragma once

#include "ShaderInterface.hpp"

#include <array>
#include <glm/glm.hpp>

namespace Engine::Render {
inline constexpr float kAvatarUnit = 1.8f / 32.0f;
inline constexpr float kAvatarHeight = 1.8f;

enum class AvatarPart : std::uint8_t {
    Pelvis,
    Torso,
    Head,
    LeftUpperArm,
    LeftForearm,
    LeftHand,
    RightUpperArm,
    RightForearm,
    RightHand,
    LeftThigh,
    LeftShin,
    LeftFoot,
    RightThigh,
    RightShin,
    RightFoot,
};
static_assert(static_cast<std::size_t>(AvatarPart::RightFoot) + 1 == kAvatarPartCount);

struct AvatarPose {
    float heading = 0.0f;
    glm::vec3 offset{ 0.0f };
    float groundLock = 1.0f;
    std::array<glm::vec3, kAvatarPartCount> angles{};

    glm::vec3& operator[](AvatarPart part) { return angles[static_cast<std::size_t>(part)]; }
    const glm::vec3& operator[](AvatarPart part) const { return angles[static_cast<std::size_t>(part)]; }
};

struct AvatarPartBox {
    glm::vec3 pivot{ 0.0f };
    glm::vec3 min{ 0.0f };
    glm::vec3 size{ 1.0f };
};

AvatarPartBox avatarPartBox(AvatarPart part);
AvatarPart avatarParent(AvatarPart part);

struct AvatarBuild {
    std::array<AvatarInstance, kAvatarPartCount> parts{};
    float lowestPoint = 0.0f;
};

AvatarBuild buildAvatar(const AvatarPose& pose, const glm::vec3& feet, float skyLight, float blockLight);
}

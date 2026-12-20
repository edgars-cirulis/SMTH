#include "AvatarModel.hpp"

#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <numbers>

namespace Engine::Render {
namespace {
using Voxel::BlockTile;

struct PartSpec {
    int parent;
    glm::vec3 pivot;
    glm::vec3 min;
    glm::vec3 size;
    std::array<BlockTile, 6> faces;
};

constexpr BlockTile kSkin = BlockTile::AvatarSkin;
constexpr BlockTile kShirt = BlockTile::AvatarShirt;
constexpr BlockTile kPants = BlockTile::AvatarPants;
constexpr BlockTile kShoe = BlockTile::AvatarShoe;

constexpr int kNoParent = -1;

const std::array<PartSpec, kAvatarPartCount>& specs()
{
    static const std::array<PartSpec, kAvatarPartCount> table{ {
        { kNoParent, { 0, 13, 0 }, { -4, -1, -2 }, { 8, 2, 4 }, { kPants, kPants, kPants, kPants, kPants, kPants } },
        { 0, { 0, 1, 0 }, { -4, 0, -2 }, { 8, 10, 4 }, { kShirt, kShirt, kShirt, kShirt, kShirt, kShirt } },
        { 1,
          { 0, 10, 0 },
          { -4, 0, -4 },
          { 8, 8, 8 },
          { BlockTile::AvatarHairSide, BlockTile::AvatarHairSide, kSkin, BlockTile::AvatarHair, BlockTile::AvatarHair,
            BlockTile::AvatarFace } },
        { 1, { 6.1f, 8, 0 }, { -2, -5, -2 }, { 4, 5, 4 }, { kShirt, kShirt, kSkin, kShirt, kShirt, kShirt } },
        { 3, { 0, -5, 0 }, { -2, -4, -2 }, { 4, 4, 4 }, { kSkin, kSkin, kSkin, kSkin, kSkin, kSkin } },
        { 4, { 0, -4, 0 }, { -1.5f, -2, -1.5f }, { 3, 2, 3 }, { kSkin, kSkin, kSkin, kSkin, kSkin, kSkin } },
        { 1, { -6.1f, 8, 0 }, { -2, -5, -2 }, { 4, 5, 4 }, { kShirt, kShirt, kSkin, kShirt, kShirt, kShirt } },
        { 6, { 0, -5, 0 }, { -2, -4, -2 }, { 4, 4, 4 }, { kSkin, kSkin, kSkin, kSkin, kSkin, kSkin } },
        { 7, { 0, -4, 0 }, { -1.5f, -2, -1.5f }, { 3, 2, 3 }, { kSkin, kSkin, kSkin, kSkin, kSkin, kSkin } },
        { 0, { 2.1f, -1, 0 }, { -2, -5, -2 }, { 4, 5, 4 }, { kPants, kPants, kPants, kPants, kPants, kPants } },
        { 9, { 0, -5, 0 }, { -2, -4, -2 }, { 4, 4, 4 }, { kPants, kPants, kPants, kPants, kPants, kPants } },
        { 10, { 0, -4, 0 }, { -2, -3, -2 }, { 4, 3, 6 }, { kShoe, kShoe, kShoe, kShoe, kShoe, kShoe } },
        { 0, { -2.1f, -1, 0 }, { -2, -5, -2 }, { 4, 5, 4 }, { kPants, kPants, kPants, kPants, kPants, kPants } },
        { 12, { 0, -5, 0 }, { -2, -4, -2 }, { 4, 4, 4 }, { kPants, kPants, kPants, kPants, kPants, kPants } },
        { 13, { 0, -4, 0 }, { -2, -3, -2 }, { 4, 3, 6 }, { kShoe, kShoe, kShoe, kShoe, kShoe, kShoe } },
    } };
    return table;
}

glm::quat orientation(const glm::vec3& angles)
{
    const glm::quat yaw = glm::angleAxis(angles.y, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::quat pitch = glm::angleAxis(angles.x, glm::vec3(1.0f, 0.0f, 0.0f));
    const glm::quat roll = glm::angleAxis(angles.z, glm::vec3(0.0f, 0.0f, 1.0f));
    return yaw * pitch * roll;
}

std::uint32_t packTiles(const std::array<BlockTile, 6>& faces, std::size_t first)
{
    std::uint32_t packed = 0;
    for (std::size_t i = 0; i < 4 && first + i < faces.size(); ++i)
        packed |= static_cast<std::uint32_t>(faces[first + i]) << (8 * i);
    return packed;
}
}

AvatarPartBox avatarPartBox(AvatarPart part)
{
    const PartSpec& spec = specs()[static_cast<std::size_t>(part)];
    return { spec.pivot, spec.min, spec.size };
}

AvatarPart avatarParent(AvatarPart part)
{
    const int parent = specs()[static_cast<std::size_t>(part)].parent;
    return parent == kNoParent ? part : static_cast<AvatarPart>(parent);
}

AvatarBuild buildAvatar(const AvatarPose& pose, const glm::vec3& feet, float skyLight, float blockLight)
{
    const std::array<PartSpec, kAvatarPartCount>& table = specs();
    const glm::mat4 heading = glm::rotate(glm::mat4(1.0f), 0.5f * std::numbers::pi_v<float> - pose.heading, glm::vec3(0.0f, 1.0f, 0.0f));
    const glm::mat4 root = heading * glm::translate(glm::mat4(1.0f), pose.offset);

    std::array<glm::mat4, kAvatarPartCount> world;
    float lowest = 1.0e9f;
    for (std::size_t i = 0; i < kAvatarPartCount; ++i) {
        const PartSpec& spec = table[i];
        const glm::mat4& parent = spec.parent == kNoParent ? root : world[static_cast<std::size_t>(spec.parent)];
        world[i] = parent * glm::translate(glm::mat4(1.0f), spec.pivot * kAvatarUnit) * glm::mat4_cast(orientation(pose.angles[i]));
        for (int corner = 0; corner < 8; ++corner) {
            const glm::vec3 point = spec.min + spec.size * glm::vec3(float(corner & 1), float((corner >> 1) & 1), float((corner >> 2) & 1));
            lowest = std::min(lowest, (world[i] * glm::vec4(point * kAvatarUnit, 1.0f)).y);
        }
    }

    AvatarBuild build;
    build.lowestPoint = lowest;
    const glm::vec3 anchor = feet + glm::vec3(0.0f, -lowest * pose.groundLock, 0.0f);
    for (std::size_t i = 0; i < kAvatarPartCount; ++i) {
        const PartSpec& spec = table[i];
        const glm::quat rotation = glm::quat_cast(glm::mat3(world[i]));
        AvatarInstance& instance = build.parts[i];
        instance.rotation = { rotation.x, rotation.y, rotation.z, rotation.w };
        instance.position = anchor + glm::vec3(world[i] * glm::vec4(spec.min * kAvatarUnit, 1.0f));
        instance.scale = kAvatarUnit;
        instance.size = spec.size;
        instance.base = { float(i * 3), float(i * 5 + 1), float(i * 7 + 2) };
        instance.skyLight = skyLight;
        instance.blockLight = blockLight;
        instance.tilesLow = packTiles(spec.faces, 0);
        instance.tilesHigh = packTiles(spec.faces, 4);
    }
    return build;
}
}

#include "Hands.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
using Engine::Render::AvatarInstance;
using Engine::Voxel::BlockTile;

constexpr glm::vec3 kX{ 1.0f, 0.0f, 0.0f };
constexpr glm::vec3 kY{ 0.0f, 1.0f, 0.0f };
constexpr glm::vec3 kZ{ 0.0f, 0.0f, 1.0f };

struct Cloth {
    BlockTile tile;
    std::uint32_t tint;
    float detail;
};

const Cloth kSkin{ BlockTile::AvatarSkin, packTint(0xd8a37c, 0.35f), 3.0f };
const Cloth kKnuckle{ BlockTile::AvatarSkin, packTint(0xc98767, 0.45f), 3.0f };
const Cloth kNail{ BlockTile::AvatarSkin, packTint(0xf0cdb4, 0.70f), 3.0f };
const Cloth kGlove{ BlockTile::Leather, packTint(0x5a3a22, 0.35f), 2.6f };
const Cloth kGloveEdge{ BlockTile::Leather, packTint(0x3a2415, 0.65f), 2.6f };
const Cloth kBracer{ BlockTile::Leather, packTint(0x6b452a, 0.25f), 2.2f };
const Cloth kBuckle{ BlockTile::GoldBlock, packTint(0xb98a3c, 0.45f), 4.0f };
const Cloth kSleeve{ BlockTile::AvatarShirt, 0, 1.8f };
const Cloth kSleeveFold{ BlockTile::AvatarShirt, packTint(0x5d2f18, 0.45f), 1.8f };

struct Joint {
    glm::vec3 at{ 0.0f };
    glm::quat turn{ 1.0f, 0.0f, 0.0f, 0.0f };

    Joint moved(glm::vec3 by) const { return { at + turn * by, turn }; }
    Joint turned(const glm::quat& by) const { return { at, turn * by }; }
};

class Limb {
   public:
    Limb(std::vector<AvatarInstance>& out, const ItemPlacement& view, float mirror, BlockLight light)
        : out(out), view(view), unit(view.size / 16.0f), mirror(mirror), light(light)
    {}

    void part(const Joint& joint, glm::vec3 centre, glm::vec3 size, const Cloth& cloth, float roundness)
    {
        const Joint shown = reflected(joint.moved(centre));
        const glm::quat turn = view.turn * shown.turn;
        AvatarInstance instance;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = view.centre + view.turn * (shown.at * unit) - turn * (0.5f * size * unit);
        instance.scale = unit;
        instance.size = size;
        instance.base = glm::vec3(0.31f, 0.17f, 0.53f) * static_cast<float>(++count);
        instance.skyLight = light.sky;
        instance.blockLight = light.block;
        std::array<BlockTile, 6> tiles;
        tiles.fill(cloth.tile);
        instance.tilesLow = packTiles(tiles, 0);
        instance.tilesHigh = packTiles(tiles, 4);
        instance.tint = cloth.tint;
        instance.form = Engine::Render::packForm(roundness, cloth.detail);
        out.push_back(instance);
    }

   private:
    Joint reflected(const Joint& joint) const
    {
        if (mirror > 0.0f)
            return joint;
        return { { -joint.at.x, joint.at.y, joint.at.z }, { joint.turn.w, joint.turn.x, -joint.turn.y, -joint.turn.z } };
    }

    std::vector<AvatarInstance>& out;
    const ItemPlacement& view;
    float unit;
    float mirror;
    BlockLight light;
    int count = 0;
};

struct FingerShape {
    glm::vec3 root;
    std::array<float, 3> lengths;
    float width;
    float lean;
};

constexpr std::array<FingerShape, 4> kFingerShapes{ { { { -2.55f, 0.30f, -7.6f }, { 3.5f, 2.3f, 1.9f }, 1.75f, 1.0f },
                                                      { { -0.80f, 0.45f, -8.0f }, { 3.9f, 2.6f, 2.0f }, 1.80f, 0.25f },
                                                      { { 0.95f, 0.35f, -7.8f }, { 3.6f, 2.4f, 1.9f }, 1.72f, -0.5f },
                                                      { { 2.55f, 0.10f, -7.2f }, { 2.8f, 1.9f, 1.7f }, 1.52f, -1.3f } } };

void appendFinger(Limb& limb, const Joint& palm, const FingerShape& shape, float curl, float spread)
{
    constexpr std::array<float, 3> kShare{ 0.92f, 1.05f, 0.62f };
    Joint joint = palm.moved(shape.root).turned(glm::angleAxis(spread * shape.lean, kY));
    for (std::size_t i = 0; i < shape.lengths.size(); ++i) {
        joint = joint.turned(glm::angleAxis(-curl * kShare[i], kX));
        const float width = shape.width * (1.0f - 0.07f * static_cast<float>(i));
        const float length = shape.lengths[i];
        const Cloth& cloth = i == 0 ? kGlove : kSkin;
        limb.part(joint, { 0.0f, 0.0f, -0.5f * length },
                  { width + (i == 0 ? 0.22f : 0.0f), width + (i == 0 ? 0.22f : 0.0f), length + 0.9f }, cloth, 0.46f * width);
        if (i == 0)
            limb.part(joint, { 0.0f, 0.0f, -length + 0.1f }, { width + 0.36f, width + 0.36f, 0.6f }, kGloveEdge, 0.28f);
        if (i == 1)
            limb.part(joint, { 0.0f, 0.28f * width, 0.1f }, { 0.86f * width, 0.62f * width, 1.1f }, kKnuckle, 0.40f);
        if (i == 2)
            limb.part(joint, { 0.0f, 0.44f * width, -length + 0.25f }, { 0.68f * width, 0.26f, 1.15f }, kNail, 0.12f);
        joint = joint.moved({ 0.0f, 0.0f, -length });
    }
}

void appendThumb(Limb& limb, const Joint& palm, const Fingers& fingers)
{
    Joint joint = palm.moved({ -2.5f, -0.7f, -1.9f })
                      .turned(glm::angleAxis(fingers.thumbOut, kY) * glm::angleAxis(-0.55f * fingers.thumbDown, kX) *
                              glm::angleAxis(-0.9f * fingers.thumbDown, kZ));
    limb.part(joint, { 0.0f, 0.0f, -1.6f }, { 2.7f, 2.5f, 4.4f }, kGlove, 1.1f);
    limb.part(joint, { 0.0f, 0.0f, -3.5f }, { 2.6f, 2.4f, 0.6f }, kGloveEdge, 0.28f);
    joint = joint.moved({ 0.0f, 0.0f, -3.2f }).turned(glm::angleAxis(-0.55f * fingers.thumbCurl, kY));
    limb.part(joint, { 0.0f, 0.0f, -1.4f }, { 2.0f, 1.85f, 3.5f }, kSkin, 0.88f);
    joint = joint.moved({ 0.0f, 0.0f, -2.8f }).turned(glm::angleAxis(-0.8f * fingers.thumbCurl, kY));
    limb.part(joint, { 0.0f, 0.0f, -1.1f }, { 1.9f, 1.7f, 3.1f }, kSkin, 0.84f);
    limb.part(joint, { 0.0f, 0.78f, -1.7f }, { 1.25f, 0.26f, 1.25f }, kNail, 0.12f);
}

void appendPalm(Limb& limb, const Joint& palm)
{
    limb.part(palm, { 0.0f, 0.0f, -4.1f }, { 7.1f, 2.9f, 8.0f }, kGlove, 1.25f);
    limb.part(palm, { -1.9f, -0.9f, -3.0f }, { 3.0f, 2.4f, 4.6f }, kGlove, 1.15f);
    limb.part(palm, { 2.1f, -0.7f, -3.2f }, { 2.6f, 2.2f, 5.4f }, kGlove, 1.05f);
    limb.part(palm, { 0.0f, 1.30f, -3.9f }, { 4.6f, 0.7f, 4.4f }, kGloveEdge, 0.33f);
    limb.part(palm, { 0.0f, 1.60f, -3.9f }, { 3.2f, 0.5f, 3.0f }, kBracer, 0.24f);
}

void appendForearm(Limb& limb, const Joint& arm, float length)
{
    limb.part(arm, { 0.0f, 0.0f, 0.8f }, { 4.6f, 3.0f, 4.4f }, kSkin, 1.35f);
    limb.part(arm, { 0.0f, 0.05f, 6.5f }, { 6.5f, 5.1f, 10.4f }, kBracer, 1.7f);
    limb.part(arm, { 0.0f, 0.05f, 1.9f }, { 6.1f, 4.7f, 1.0f }, kGloveEdge, 0.42f);
    for (const float along : { 4.9f, 8.7f }) {
        limb.part(arm, { 0.0f, 0.05f, along }, { 7.1f, 5.6f, 1.2f }, kGloveEdge, 0.5f);
        limb.part(arm, { -0.4f, 2.85f, along }, { 1.7f, 0.5f, 1.7f }, kBuckle, 0.2f);
    }
    limb.part(arm, { 0.0f, 0.0f, 12.6f }, { 8.6f, 7.1f, 2.6f }, kSleeveFold, 1.2f);
    limb.part(arm, { 0.0f, 0.0f, 14.6f }, { 8.9f, 7.4f, 2.4f }, kSleeve, 1.15f);
    const float rest = std::max(length - 15.0f, 4.0f);
    limb.part(arm, { 0.0f, 0.0f, 15.0f + 0.5f * rest }, { 8.4f, 7.0f, rest }, kSleeve, 2.4f);
}

glm::quat towards(const glm::vec3& back, const glm::vec3& up)
{
    const glm::vec3 z = glm::normalize(back);
    const glm::vec3 x = glm::normalize(glm::cross(up, z));
    return glm::quat_cast(glm::mat3(x, glm::cross(z, x), z));
}
}

Fingers blend(const Fingers& from, const Fingers& to, float share) noexcept
{
    const auto between = [share](float a, float b) { return a + (b - a) * share; };
    Fingers out;
    for (std::size_t i = 0; i < out.curl.size(); ++i)
        out.curl[i] = between(from.curl[i], to.curl[i]);
    out.spread = between(from.spread, to.spread);
    out.thumbOut = between(from.thumbOut, to.thumbOut);
    out.thumbCurl = between(from.thumbCurl, to.thumbCurl);
    out.thumbDown = between(from.thumbDown, to.thumbDown);
    return out;
}

void appendArm(std::vector<AvatarInstance>& out, const Arm& arm, const ItemPlacement& view, BlockLight light)
{
    Limb limb(out, view, arm.left ? -1.0f : 1.0f, light);
    const auto mirrored = [&arm](glm::vec3 point) { return arm.left ? glm::vec3(-point.x, point.y, point.z) : point; };
    const float unit = kArmSize / 16.0f;
    const glm::quat turn = arm.left ? glm::quat(arm.hand.w, arm.hand.x, -arm.hand.y, -arm.hand.z) : arm.hand;
    const Joint palm{ mirrored(arm.wrist) / unit, turn };
    const glm::vec3 reach = mirrored(arm.elbow) / unit - palm.at;
    appendPalm(limb, palm);
    for (std::size_t i = 0; i < kFingerShapes.size(); ++i)
        appendFinger(limb, palm, kFingerShapes[i], arm.fingers.curl[i], arm.fingers.spread);
    appendThumb(limb, palm, arm.fingers);
    const glm::quat forearm = towards(reach, turn * kY);
    appendForearm(limb, { palm.at, forearm }, glm::length(reach));
}
}

#include "MobModels.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>
#include <numbers>

namespace Game {
namespace {
using Engine::Voxel::BlockTile;
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kUnit = 1.0f / 16.0f;

enum class Joint : std::uint8_t {
    Fixed,
    Body,
    Neck,
    Head,
    Tail,
    FrontLeft,
    FrontRight,
    BackLeft,
    BackRight,
    FrontLeftShin,
    FrontRightShin,
    BackLeftShin,
    BackRightShin,
    LeftArm,
    RightArm,
    LeftForearm,
    RightForearm,
    LeftWing,
    RightWing,
    Leg0,
    Leg1,
    Leg2,
    Leg3,
    Leg4,
    Leg5,
    Leg6,
    Leg7,
    Knee,
    Wool,
    Collar,
    Count,
};
constexpr std::size_t kJoints = static_cast<std::size_t>(Joint::Count);

struct Bone {
    int parent = -1;
    glm::vec3 pivot{ 0.0f };
    glm::vec3 min{ 0.0f };
    glm::vec3 size{ 1.0f };
    std::array<BlockTile, 6> faces{};
    Joint joint = Joint::Fixed;
    glm::vec3 rest{ 0.0f };
};

std::array<BlockTile, 6> all(BlockTile tile)
{
    std::array<BlockTile, 6> faces;
    faces.fill(tile);
    return faces;
}

class Skeleton {
   public:
    int add(int parent, glm::vec3 pivot, glm::vec3 min, glm::vec3 size, BlockTile tile, Joint joint = Joint::Fixed, glm::vec3 rest = {})
    {
        bones.push_back({ parent, pivot, min, size, all(tile), joint, rest });
        return static_cast<int>(bones.size()) - 1;
    }
    int centred(int parent, glm::vec3 centre, glm::vec3 size, BlockTile tile, Joint joint = Joint::Fixed, glm::vec3 rest = {})
    {
        return add(parent, centre, -0.5f * size, size, tile, joint, rest);
    }
    void eyes(int head, float apart, float y, float z, float size, BlockTile tile)
    {
        for (const float side : { -1.0f, 1.0f }) {
            centred(head, { side * apart, y, z }, { 0.5f, size, size }, tile);
            centred(head, { side * (apart + 0.15f), y + 0.25f * size, z + 0.2f * size }, glm::vec3(0.45f * size), BlockTile::WoolWhite);
        }
    }

    std::vector<Bone> bones;
};

struct Quadruped {
    glm::vec3 body;
    float leg;
    float thick;
    BlockTile hide;
    BlockTile legs;
    BlockTile hoof;
    BlockTile snout;
    glm::vec3 head;
    glm::vec3 headAt;
    glm::vec3 muzzle;
    float neckThick;
};

struct QuadrupedParts {
    int body = 0;
    int head = 0;
};

QuadrupedParts addQuadruped(Skeleton& s, const Quadruped& q)
{
    QuadrupedParts parts;
    const glm::vec3 half = 0.5f * q.body;
    parts.body = s.centred(-1, { 0, q.leg + half.y - 0.6f, 0 }, q.body, q.hide, Joint::Body);
    s.centred(parts.body, { 0, 0.25f, half.z * 0.42f }, { q.body.x * 1.07f, q.body.y * 0.92f, q.body.z * 0.40f }, q.hide);
    s.centred(parts.body, { 0, 0.15f, -half.z * 0.5f }, { q.body.x * 1.05f, q.body.y * 0.95f, q.body.z * 0.36f }, q.hide);
    const glm::vec3 neckAt{ 0, half.y * 0.4f, half.z - 0.6f };
    const glm::vec3 reach = q.headAt - neckAt;
    const int neck = s.add(parts.body, neckAt, glm::vec3(0.0f), glm::vec3(0.01f), q.hide, Joint::Neck);
    const float length = glm::length(reach);
    const float lean = -std::atan2(reach.y, reach.z);
    s.add(neck, {}, { -0.5f * q.neckThick, -0.5f * q.neckThick, -1.0f }, { q.neckThick, q.neckThick, length + 1.6f }, q.hide, Joint::Fixed,
          { lean, 0, 0 });
    parts.head = s.add(neck, reach, { -0.5f * q.head.x, -0.5f * q.head.y, -0.6f }, q.head, q.hide, Joint::Head);
    if (q.muzzle.x > 0.0f)
        s.add(parts.head, { 0, -0.5f * q.head.y + 0.5f * q.muzzle.y + 0.1f, q.head.z - 1.0f },
              { -0.5f * q.muzzle.x, -0.5f * q.muzzle.y, 0.0f }, q.muzzle, q.snout);

    const std::array<Joint, 4> thighs{ Joint::FrontLeft, Joint::FrontRight, Joint::BackLeft, Joint::BackRight };
    const std::array<Joint, 4> shins{ Joint::FrontLeftShin, Joint::FrontRightShin, Joint::BackLeftShin, Joint::BackRightShin };
    for (std::size_t i = 0; i < 4; ++i) {
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const float end = i < 2 ? 1.0f : -1.0f;
        const float upper = q.leg * 0.52f;
        const float lower = q.leg - upper;
        const int thigh = s.add(parts.body, { side * (half.x - 0.55f * q.thick), -half.y + 0.6f, end * (half.z - 0.72f * q.thick) },
                                { -0.5f * q.thick, -upper, -0.5f * q.thick }, { q.thick, upper + 1.2f, q.thick }, q.hide, thighs[i]);
        const float slim = q.thick * 0.72f;
        const int shin =
            s.add(thigh, { 0, -upper, 0 }, { -0.5f * slim, -lower, -0.5f * slim }, { slim, lower + 0.3f, slim }, q.legs, shins[i]);
        s.add(shin, { 0, -lower, 0 }, { -0.55f * slim, -0.02f, -0.55f * slim }, { slim * 1.1f, 1.2f, slim * 1.18f }, q.hoof);
    }
    return parts;
}

void addEars(Skeleton& s, int head, glm::vec3 at, glm::vec3 size, float roll, BlockTile tile)
{
    for (const float side : { -1.0f, 1.0f })
        s.centred(head, { side * at.x, at.y, at.z }, size, tile, Joint::Fixed, { 0, 0, -side * roll });
}

Skeleton buildCow()
{
    Skeleton s;
    const QuadrupedParts p = addQuadruped(s, { .body = { 10, 9.4f, 17 },
                                               .leg = 10,
                                               .thick = 3.4f,
                                               .hide = BlockTile::CowHide,
                                               .legs = BlockTile::CowHide,
                                               .hoof = BlockTile::CoalBlock,
                                               .snout = BlockTile::PigSkin,
                                               .head = { 6.4f, 6.4f, 7 },
                                               .headAt = { 0, 5.4f, 11 },
                                               .muzzle = { 5.4f, 3.6f, 2.6f },
                                               .neckThick = 5.2f });
    addEars(s, p.head, { 4.2f, 1.6f, 1.4f }, { 3.0f, 1.4f, 0.9f }, 0.35f, BlockTile::CowHide);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(p.head, { side * 3.3f, 3.6f, 1.2f }, { 1.2f, 2.2f, 1.2f }, BlockTile::Bone, Joint::Fixed, { 0, 0, -side * 0.5f });
        s.centred(p.head, { side * 4.0f, 5.2f, 1.2f }, { 0.8f, 1.8f, 0.8f }, BlockTile::Bone, Joint::Fixed, { 0, 0, side * 0.2f });
        s.centred(p.head, { side * 1.4f, -1.6f, 8.7f }, { 0.8f, 0.6f, 0.2f }, BlockTile::CoalBlock);
    }
    s.eyes(p.head, 3.2f, 0.9f, 3.8f, 1.3f, BlockTile::CoalBlock);
    s.centred(p.body, { 0, -5.0f, -4.4f }, { 4.4f, 1.8f, 4.0f }, BlockTile::PigSkin);
    const int tail = s.add(p.body, { 0, 3.4f, -8.6f }, { -0.5f, -7.4f, -0.5f }, { 1, 7.4f, 1 }, BlockTile::CowHide, Joint::Tail);
    s.centred(tail, { 0, -8.0f, 0 }, { 1.7f, 2.2f, 1.7f }, BlockTile::CoalBlock);
    return s;
}

Skeleton buildPig()
{
    Skeleton s;
    const QuadrupedParts p = addQuadruped(s, { .body = { 9.4f, 8.2f, 14 },
                                               .leg = 5.4f,
                                               .thick = 3.2f,
                                               .hide = BlockTile::PigSkin,
                                               .legs = BlockTile::PigSkin,
                                               .hoof = BlockTile::Leather,
                                               .snout = BlockTile::PigSkin,
                                               .head = { 7.4f, 6.8f, 6 },
                                               .headAt = { 0, 1.6f, 7.6f },
                                               .muzzle = { 3.6f, 2.8f, 2.0f },
                                               .neckThick = 6.0f });
    addEars(s, p.head, { 2.8f, 3.6f, 2.6f }, { 2.4f, 2.4f, 0.8f }, 0.3f, BlockTile::PigSkin);
    for (const float side : { -1.0f, 1.0f })
        s.centred(p.head, { side * 0.8f, -1.8f, 7.05f }, { 0.7f, 0.9f, 0.2f }, BlockTile::Leather);
    s.eyes(p.head, 3.7f, 0.9f, 3.6f, 1.1f, BlockTile::CoalBlock);
    const int tail = s.centred(p.body, { 0, 2.0f, -7.4f }, { 0.8f, 0.8f, 1.8f }, BlockTile::PigSkin, Joint::Tail);
    s.centred(tail, { 0.6f, 0.5f, -1.0f }, { 1.6f, 0.7f, 0.7f }, BlockTile::PigSkin);
    return s;
}

Skeleton buildSheep()
{
    Skeleton s;
    const QuadrupedParts p = addQuadruped(s, { .body = { 8, 7.6f, 13.6f },
                                               .leg = 8.4f,
                                               .thick = 2.8f,
                                               .hide = BlockTile::SheepSkin,
                                               .legs = BlockTile::SheepSkin,
                                               .hoof = BlockTile::CoalBlock,
                                               .snout = BlockTile::SheepSkin,
                                               .head = { 4.8f, 5.4f, 6.2f },
                                               .headAt = { 0, 4.8f, 8.6f },
                                               .muzzle = { 3.6f, 2.8f, 1.6f },
                                               .neckThick = 4.0f });
    s.centred(p.body, { 0, 0.5f, -0.4f }, { 11.4f, 9.8f, 15.4f }, BlockTile::WoolWhite, Joint::Wool);
    s.centred(p.body, { 0, 1.0f, -0.4f }, { 12.4f, 7.4f, 12.8f }, BlockTile::WoolWhite, Joint::Wool);
    s.centred(p.body, { 0, 1.6f, -0.4f }, { 9.2f, 10.0f, 11.6f }, BlockTile::WoolWhite, Joint::Wool);
    s.centred(p.head, { 0, 2.6f, 0.9f }, { 5.8f, 2.6f, 3.8f }, BlockTile::WoolWhite, Joint::Wool);
    addEars(s, p.head, { 3.4f, 0.8f, 1.2f }, { 2.6f, 1.2f, 0.8f }, -0.3f, BlockTile::SheepSkin);
    s.eyes(p.head, 2.4f, 0.6f, 3.4f, 1.0f, BlockTile::CoalBlock);
    s.centred(p.body, { 0, 1.0f, -8.0f }, { 2.4f, 3.0f, 1.6f }, BlockTile::WoolWhite, Joint::Tail);
    return s;
}

Skeleton buildDeer()
{
    Skeleton s;
    const QuadrupedParts p = addQuadruped(s, { .body = { 6.8f, 7.4f, 14 },
                                               .leg = 11.4f,
                                               .thick = 2.4f,
                                               .hide = BlockTile::DeerFur,
                                               .legs = BlockTile::DeerFur,
                                               .hoof = BlockTile::CoalBlock,
                                               .snout = BlockTile::DeerFur,
                                               .head = { 4.0f, 4.2f, 5.0f },
                                               .headAt = { 0, 9.4f, 8.6f },
                                               .muzzle = { 2.6f, 2.4f, 2.6f },
                                               .neckThick = 3.2f });
    addEars(s, p.head, { 2.9f, 1.8f, 0.6f }, { 2.6f, 1.6f, 0.7f }, 0.5f, BlockTile::DeerFur);
    s.eyes(p.head, 2.0f, 0.5f, 2.8f, 1.0f, BlockTile::CoalBlock);
    s.centred(p.head, { 0, -0.8f, 7.1f }, { 1.4f, 1.0f, 0.5f }, BlockTile::CoalBlock);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(p.head, { side * 1.8f, 4.0f, 0.4f }, { 0.8f, 4.4f, 0.8f }, BlockTile::Bone, Joint::Fixed, { -0.3f, 0, -side * 0.35f });
        s.centred(p.head, { side * 3.2f, 7.0f, -0.2f }, { 0.7f, 4.0f, 0.7f }, BlockTile::Bone, Joint::Fixed, { 0.1f, 0, -side * 0.5f });
        s.centred(p.head, { side * 2.6f, 5.8f, 1.8f }, { 0.6f, 3.0f, 0.6f }, BlockTile::Bone, Joint::Fixed, { 0.9f, 0, -side * 0.2f });
        s.centred(p.head, { side * 3.9f, 6.6f, 1.2f }, { 0.6f, 2.6f, 0.6f }, BlockTile::Bone, Joint::Fixed, { 0.7f, 0, -side * 0.5f });
    }
    s.centred(p.body, { 0, 2.4f, -7.4f }, { 2.0f, 2.6f, 1.2f }, BlockTile::WoolWhite, Joint::Tail);
    s.centred(p.body, { 0, -3.4f, -0.4f }, { 5.0f, 1.2f, 11.0f }, BlockTile::SheepSkin);
    return s;
}

Skeleton buildWolf()
{
    Skeleton s;
    const QuadrupedParts p = addQuadruped(s, { .body = { 5.8f, 6.0f, 13 },
                                               .leg = 7.8f,
                                               .thick = 2.3f,
                                               .hide = BlockTile::WolfFur,
                                               .legs = BlockTile::WolfFur,
                                               .hoof = BlockTile::WolfFur,
                                               .snout = BlockTile::SheepSkin,
                                               .head = { 5.4f, 5.0f, 4.6f },
                                               .headAt = { 0, 3.8f, 7.4f },
                                               .muzzle = { 2.6f, 2.3f, 3.6f },
                                               .neckThick = 4.4f });
    s.centred(p.body, { 0, 0.5f, 3.4f }, { 7.4f, 7.2f, 5.4f }, BlockTile::WolfFur);
    for (const float side : { -1.0f, 1.0f })
        s.centred(p.head, { side * 1.8f, 3.4f, 1.0f }, { 1.5f, 2.6f, 0.9f }, BlockTile::WolfFur);
    s.eyes(p.head, 2.7f, 0.6f, 2.8f, 0.9f, BlockTile::CoalBlock);
    s.centred(p.head, { 0, -0.5f, 7.3f }, { 1.4f, 1.0f, 0.6f }, BlockTile::CoalBlock);
    s.centred(p.head, { 0, -0.6f, -0.8f }, { 5.0f, 5.0f, 1.0f }, BlockTile::ConcreteRed, Joint::Collar);
    const int tail =
        s.add(p.body, { 0, 1.8f, -6.4f }, { -1.0f, -1.0f, -6.6f }, { 2.0f, 2.0f, 6.6f }, BlockTile::WolfFur, Joint::Tail, { -0.55f, 0, 0 });
    s.centred(tail, { 0, 0, -6.8f }, { 1.4f, 1.4f, 1.6f }, BlockTile::SheepSkin);
    return s;
}

Skeleton buildChicken()
{
    Skeleton s;
    const int body = s.centred(-1, { 0, 6.6f, 0 }, { 5.6f, 5.4f, 7.2f }, BlockTile::WoolWhite, Joint::Body);
    s.centred(body, { 0, 0.4f, 2.6f }, { 4.6f, 4.6f, 3.0f }, BlockTile::WoolWhite);
    const int neck = s.add(body, { 0, 1.8f, 3.0f }, { -1.2f, -0.6f, -1.2f }, { 2.4f, 4.4f, 2.4f }, BlockTile::WoolWhite, Joint::Neck);
    const int head = s.add(neck, { 0, 3.6f, 0.2f }, { -1.6f, -0.4f, -1.5f }, { 3.2f, 3.2f, 3.2f }, BlockTile::WoolWhite, Joint::Head);
    s.centred(head, { 0, 1.0f, 2.4f }, { 1.4f, 1.0f, 1.8f }, BlockTile::DyedOrange);
    s.centred(head, { 0, -0.4f, 1.9f }, { 0.9f, 1.4f, 0.6f }, BlockTile::ConcreteRed);
    s.centred(head, { 0, 3.3f, 0.2f }, { 0.7f, 1.3f, 2.4f }, BlockTile::ConcreteRed);
    s.eyes(head, 1.6f, 1.5f, 0.7f, 0.7f, BlockTile::CoalBlock);
    for (const float side : { -1.0f, 1.0f })
        s.add(body, { side * 2.9f, 1.8f, 0.2f }, { side > 0 ? 0.0f : -0.8f, -3.6f, -2.8f }, { 0.8f, 3.8f, 5.6f }, BlockTile::WoolWhite,
              side > 0 ? Joint::LeftWing : Joint::RightWing);
    s.centred(body, { 0, 2.4f, -4.0f }, { 3.0f, 3.4f, 1.6f }, BlockTile::WoolWhite, Joint::Tail, { 0.5f, 0, 0 });
    for (const float side : { -1.0f, 1.0f }) {
        const int leg = s.add(body, { side * 1.4f, -2.6f, 0 }, { -0.35f, -4.0f, -0.35f }, { 0.7f, 4.2f, 0.7f }, BlockTile::DyedOrange,
                              side > 0 ? Joint::FrontLeft : Joint::FrontRight);
        s.add(leg, { 0, -4.0f, 0 }, { -1.1f, 0.0f, -0.7f }, { 2.2f, 0.4f, 2.6f }, BlockTile::DyedOrange);
    }
    return s;
}

struct Build {
    BlockTile head;
    BlockTile torso;
    BlockTile arm;
    BlockTile hand;
    BlockTile legs;
    BlockTile feet;
};

struct HumanParts {
    int torso = 0;
    int head = 0;
};

HumanParts addHuman(Skeleton& s, const Build& b, float limb)
{
    HumanParts p;
    const int pelvis = s.centred(-1, { 0, 14, 0 }, { 7.6f, 3, 4 }, b.legs, Joint::Body);
    p.torso = s.add(pelvis, { 0, 1, 0 }, { -4, 0, -2.1f }, { 8, 10.4f, 4.2f }, b.torso);
    p.head = s.add(p.torso, { 0, 10.4f, 0 }, { -3.7f, 0, -3.7f }, { 7.4f, 7.6f, 7.4f }, b.head, Joint::Head);
    for (const float side : { 1.0f, -1.0f }) {
        const bool left = side > 0;
        const int arm = s.add(p.torso, { side * (4.0f + 0.5f * limb), 9.2f, 0 }, { -0.5f * limb, -5.4f, -0.5f * limb },
                              { limb, 6.4f, limb }, b.arm, left ? Joint::LeftArm : Joint::RightArm);
        s.add(arm, { 0, -5.4f, 0 }, { -0.46f * limb, -5.6f, -0.46f * limb }, { 0.92f * limb, 5.6f, 0.92f * limb }, b.hand,
              left ? Joint::LeftForearm : Joint::RightForearm);
        const int thigh = s.add(pelvis, { side * 2.0f, -0.8f, 0 }, { -0.5f * limb, -6.4f, -0.5f * limb }, { limb, 6.6f, limb }, b.legs,
                                left ? Joint::FrontLeft : Joint::FrontRight);
        const int shin = s.add(thigh, { 0, -6.4f, 0 }, { -0.47f * limb, -6.8f, -0.47f * limb }, { 0.94f * limb, 6.8f, 0.94f * limb },
                               b.legs, left ? Joint::FrontLeftShin : Joint::FrontRightShin);
        s.add(shin, { 0, -6.8f, 0 }, { -0.52f * limb, 0, -0.52f * limb }, { 1.04f * limb, 2.0f, 1.04f * limb + 1.4f }, b.feet);
    }
    return p;
}

Skeleton buildZombie()
{
    Skeleton s;
    const HumanParts p = addHuman(s,
                                  { .head = BlockTile::RottenSkin,
                                    .torso = BlockTile::RottenCloth,
                                    .arm = BlockTile::RottenCloth,
                                    .hand = BlockTile::RottenSkin,
                                    .legs = BlockTile::DyedBlue,
                                    .feet = BlockTile::Leather },
                                  3.8f);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(p.head, { side * 1.7f, 4.4f, 3.6f }, { 1.9f, 1.2f, 0.5f }, BlockTile::CoalBlock);
        s.centred(p.head, { side * 1.7f, 4.35f, 3.78f }, { 0.7f, 0.7f, 0.3f }, BlockTile::EyeRed);
    }
    s.centred(p.head, { 0, 1.6f, 3.6f }, { 3.4f, 0.9f, 0.5f }, BlockTile::CoalBlock);
    s.centred(p.head, { 0, 5.6f, 3.75f }, { 5.6f, 0.9f, 0.5f }, BlockTile::RottenSkin);
    s.centred(p.head, { 0, 7.7f, -0.6f }, { 6.8f, 0.9f, 5.6f }, BlockTile::AvatarHair);
    s.centred(p.torso, { 1.6f, 4.2f, 2.05f }, { 2.6f, 3.0f, 0.4f }, BlockTile::RottenSkin);
    s.centred(p.torso, { -2.4f, 7.8f, 2.05f }, { 1.6f, 2.0f, 0.4f }, BlockTile::RottenSkin);
    return s;
}

Skeleton buildSkeleton()
{
    Skeleton s;
    constexpr BlockTile bone = BlockTile::Bone;
    const int pelvis = s.centred(-1, { 0, 14, 0 }, { 6.0f, 2.2f, 2.6f }, bone, Joint::Body);
    const int spine = s.add(pelvis, { 0, 1, 0 }, { -0.7f, 0, -0.7f }, { 1.4f, 10.4f, 1.4f }, bone);
    for (int i = 0; i < 4; ++i) {
        const float y = 3.4f + 1.9f * static_cast<float>(i);
        const float wide = 5.4f + 0.5f * static_cast<float>(i);
        s.centred(spine, { 0, y, 1.4f }, { wide, 0.8f, 0.8f }, bone);
        s.centred(spine, { 0, y, -1.0f }, { wide, 0.8f, 0.8f }, bone);
        for (const float side : { -1.0f, 1.0f })
            s.centred(spine, { side * 0.5f * wide, y, 0.2f }, { 0.8f, 0.8f, 3.0f }, bone);
    }
    s.centred(spine, { 0, 10.0f, 0 }, { 8.2f, 1.2f, 1.6f }, bone);
    const int head = s.add(spine, { 0, 10.8f, 0 }, { -3.4f, 0.8f, -3.4f }, { 6.8f, 5.8f, 6.8f }, bone, Joint::Head);
    s.centred(head, { 0, 0.7f, 0.6f }, { 5.2f, 1.4f, 5.0f }, bone);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(head, { side * 1.6f, 3.6f, 3.3f }, { 1.8f, 1.7f, 0.5f }, BlockTile::CoalBlock);
        s.centred(head, { side * 1.6f, 3.6f, 3.45f }, { 0.6f, 0.6f, 0.4f }, BlockTile::EyeCold);
    }
    s.centred(head, { 0, 2.0f, 3.35f }, { 0.8f, 1.0f, 0.4f }, BlockTile::CoalBlock);
    for (int i = -2; i <= 2; ++i)
        s.centred(head, { 0.9f * static_cast<float>(i), 0.9f, 3.15f }, { 0.25f, 1.1f, 0.3f }, BlockTile::CoalBlock);
    for (const float side : { 1.0f, -1.0f }) {
        const bool left = side > 0;
        const int arm = s.add(spine, { side * 4.6f, 9.8f, 0 }, { -0.7f, -5.6f, -0.7f }, { 1.4f, 6.0f, 1.4f }, bone,
                              left ? Joint::LeftArm : Joint::RightArm);
        const int fore = s.add(arm, { 0, -5.6f, 0 }, { -0.6f, -5.2f, -0.6f }, { 1.2f, 5.4f, 1.2f }, bone,
                               left ? Joint::LeftForearm : Joint::RightForearm);
        s.centred(fore, { 0, -5.6f, 0 }, { 1.8f, 1.6f, 1.6f }, bone);
        const int thigh = s.add(pelvis, { side * 2.0f, -0.8f, 0 }, { -0.8f, -6.4f, -0.8f }, { 1.6f, 6.6f, 1.6f }, bone,
                                left ? Joint::FrontLeft : Joint::FrontRight);
        const int shin = s.add(thigh, { 0, -6.4f, 0 }, { -0.7f, -6.8f, -0.7f }, { 1.4f, 6.8f, 1.4f }, bone,
                               left ? Joint::FrontLeftShin : Joint::FrontRightShin);
        s.add(shin, { 0, -6.8f, 0 }, { -1.0f, 0, -1.0f }, { 2.0f, 1.0f, 3.6f }, bone);
    }
    return s;
}

Skeleton buildSpider()
{
    Skeleton s;
    constexpr BlockTile hide = BlockTile::SpiderHide;
    const int body = s.centred(-1, { 0, 7.4f, 0 }, { 6.4f, 5.0f, 6.0f }, hide, Joint::Body);
    const int rear = s.centred(body, { 0, 1.4f, -7.6f }, { 9.6f, 7.8f, 10.4f }, hide, Joint::Tail);
    s.centred(rear, { 0, 0.4f, -0.4f }, { 10.6f, 5.4f, 8.0f }, hide);
    s.centred(rear, { 0, 1.0f, -0.2f }, { 7.4f, 7.4f, 7.6f }, hide);
    s.centred(rear, { 0, 3.95f, 0.6f }, { 2.2f, 0.5f, 5.0f }, BlockTile::ConcreteRed);
    const int head = s.add(body, { 0, 0.4f, 2.8f }, { -3.2f, -2.4f, 0 }, { 6.4f, 5.2f, 5.0f }, hide, Joint::Head);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(head, { side * 1.3f, 0.6f, 5.0f }, { 1.4f, 1.3f, 0.5f }, BlockTile::EyeRed);
        s.centred(head, { side * 2.6f, 1.3f, 4.9f }, { 0.8f, 0.8f, 0.5f }, BlockTile::EyeRed);
        s.centred(head, { side * 0.9f, 2.0f, 4.95f }, { 0.7f, 0.6f, 0.5f }, BlockTile::EyeRed);
        s.centred(head, { side * 1.2f, -2.4f, 5.0f }, { 0.9f, 2.2f, 0.9f }, BlockTile::CoalBlock, Joint::Fixed, { 0.3f, 0, side * 0.2f });
    }
    for (int i = 0; i < 8; ++i) {
        const float side = i % 2 == 0 ? 1.0f : -1.0f;
        const int row = i / 2;
        const float yaw = 0.75f - 0.5f * static_cast<float>(row);
        const auto joint = static_cast<Joint>(static_cast<int>(Joint::Leg0) + i);
        const int thigh =
            s.add(body, { side * 2.8f, 0.2f, 2.4f - 1.5f * static_cast<float>(row) }, { side > 0 ? 0.0f : -8.0f, -0.6f, -0.6f },
                  { 8.0f, 1.2f, 1.2f }, hide, joint, { 0, -side * yaw, side * 0.62f });
        s.add(thigh, { side * 7.8f, 0, 0 }, { side > 0 ? 0.0f : -12.4f, -0.45f, -0.45f }, { 12.4f, 0.9f, 0.9f }, hide, Joint::Knee,
              { 0, 0, -side * 1.68f });
    }
    return s;
}

Skeleton buildWarden()
{
    Skeleton s;
    constexpr BlockTile rune = BlockTile::RuneStone;
    constexpr BlockTile rock = BlockTile::Deepslate;
    constexpr BlockTile glow = BlockTile::EyeCold;
    const int pelvis = s.centred(-1, { 0, 17, 0 }, { 11, 4.4f, 7 }, rock, Joint::Body);
    const int torso = s.add(pelvis, { 0, 1.6f, 0 }, { -7.4f, 0, -4.6f }, { 14.8f, 15, 9.2f }, rune);
    s.centred(torso, { 0, 11.4f, 0 }, { 18.4f, 6.4f, 11 }, rock);
    s.centred(torso, { 0, 8.0f, 4.7f }, { 4.4f, 4.4f, 1.0f }, rock, Joint::Fixed, { 0, 0, 0.785f });
    s.centred(torso, { 0, 8.0f, 5.0f }, { 2.8f, 2.8f, 1.0f }, glow, Joint::Fixed, { 0, 0, 0.785f });
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(torso, { side * 4.6f, 4.0f, 4.7f }, { 0.8f, 5.6f, 0.6f }, glow, Joint::Fixed, { 0, 0, side * 0.35f });
        s.centred(torso, { side * 10.0f, 15.0f, 0 }, { 6.6f, 5.0f, 9.0f }, rune, Joint::Fixed, { 0, 0, -side * 0.3f });
        s.centred(torso, { side * 11.4f, 18.6f, -1.0f }, { 2.0f, 4.6f, 2.0f }, glow, Joint::Fixed, { 0.2f, 0, -side * 0.4f });
    }
    const int head = s.add(torso, { 0, 14.8f, 1.4f }, { -4.2f, 0, -4.0f }, { 8.4f, 8.0f, 8.0f }, rune, Joint::Head);
    s.centred(head, { 0, 1.0f, 3.2f }, { 7.0f, 2.6f, 2.6f }, rock);
    s.centred(head, { 0, 6.6f, 3.6f }, { 8.8f, 1.8f, 1.6f }, rock);
    for (const float side : { -1.0f, 1.0f }) {
        s.centred(head, { side * 2.0f, 4.4f, 4.0f }, { 2.0f, 1.1f, 0.6f }, glow, Joint::Fixed, { 0, 0, side * 0.25f });
        s.centred(head, { side * 4.6f, 9.2f, -1.0f }, { 1.8f, 6.0f, 1.8f }, rock, Joint::Fixed, { -0.2f, 0, -side * 0.45f });
        s.centred(head, { side * 5.9f, 12.6f, -1.6f }, { 1.2f, 3.6f, 1.2f }, glow, Joint::Fixed, { -0.2f, 0, -side * 0.2f });
    }
    for (const float side : { 1.0f, -1.0f }) {
        const bool left = side > 0;
        const int arm = s.add(torso, { side * 11.0f, 12.6f, 0 }, { -2.6f, -8.4f, -2.6f }, { 5.2f, 9.6f, 5.2f }, rock,
                              left ? Joint::LeftArm : Joint::RightArm);
        const int fore = s.add(arm, { 0, -8.4f, 0 }, { -3.2f, -10.4f, -3.2f }, { 6.4f, 10.8f, 6.4f }, rune,
                               left ? Joint::LeftForearm : Joint::RightForearm);
        s.centred(fore, { 0, -11.6f, 0 }, { 7.4f, 4.6f, 7.4f }, rock);
        s.centred(fore, { side * 3.3f, -5.0f, 0 }, { 0.5f, 6.4f, 1.4f }, glow);
        const int thigh = s.add(pelvis, { side * 4.0f, -1.2f, 0 }, { -2.7f, -7.4f, -2.8f }, { 5.4f, 8.4f, 5.6f }, rock,
                                left ? Joint::FrontLeft : Joint::FrontRight);
        const int shin = s.add(thigh, { 0, -7.4f, 0 }, { -3.0f, -8.4f, -3.0f }, { 6.0f, 8.6f, 6.0f }, rune,
                               left ? Joint::FrontLeftShin : Joint::FrontRightShin);
        s.add(shin, { 0, -8.4f, 0 }, { -3.4f, 0, -3.4f }, { 6.8f, 2.6f, 8.8f }, rock);
    }
    return s;
}

const std::vector<Bone>& bonesOf(MobKind kind)
{
    static const std::array<std::vector<Bone>, kMobKinds> table{
        buildCow().bones,  buildPig().bones,    buildSheep().bones,    buildChicken().bones, buildDeer().bones,
        buildWolf().bones, buildZombie().bones, buildSkeleton().bones, buildSpider().bones,  buildWarden().bones,
    };
    return table[static_cast<std::size_t>(kind)];
}

bool isHuman(MobKind kind)
{
    return kind == MobKind::Zombie || kind == MobKind::Skeleton || kind == MobKind::Warden;
}

using Angles = std::array<glm::vec3, kJoints>;

glm::vec3& at(Angles& angles, Joint joint)
{
    return angles[static_cast<std::size_t>(joint)];
}

void poseLegs(Angles& angles, const MobPose& pose, bool human)
{
    const float swing = pose.walkAmount * (human ? 0.75f : 0.62f);
    const auto leg = [&](Joint thigh, Joint shin, float phase) {
        const float s = std::sin(pose.walkPhase + phase);
        const float c = std::cos(pose.walkPhase + phase);
        at(angles, thigh).x = -swing * s;
        at(angles, shin).x = swing * (0.35f + 0.85f * std::max(0.0f, c)) * (pose.walkAmount > 0.02f ? 1.0f : 0.0f);
    };
    leg(Joint::FrontLeft, Joint::FrontLeftShin, 0.0f);
    leg(Joint::FrontRight, Joint::FrontRightShin, kPi);
    leg(Joint::BackLeft, Joint::BackLeftShin, kPi * 0.9f);
    leg(Joint::BackRight, Joint::BackRightShin, -0.1f * kPi);
}

void poseArms(Angles& angles, MobKind kind, const MobPose& pose)
{
    const float swing = pose.walkAmount * 0.6f * std::sin(pose.walkPhase);
    const float breath = 0.03f * std::sin(pose.time * 1.7f);
    const float hit = std::sin(kPi * std::clamp(pose.attack, 0.0f, 1.0f));
    if (kind == MobKind::Zombie) {
        const float raise = 0.35f + 0.95f * pose.alert;
        at(angles, Joint::LeftArm) = { -raise + 0.3f * swing + breath - 0.9f * hit, 0, 0.06f };
        at(angles, Joint::RightArm) = { -raise - 0.3f * swing - breath - 0.9f * hit, 0, -0.06f };
        at(angles, Joint::LeftForearm).x = -0.25f + 0.5f * hit;
        at(angles, Joint::RightForearm).x = -0.35f + 0.5f * hit;
    } else if (kind == MobKind::Skeleton) {
        at(angles, Joint::LeftArm) = { -1.5f * pose.alert + (1.0f - pose.alert) * swing, -0.25f * pose.alert, 0.05f };
        at(angles, Joint::RightArm) = { -1.35f * pose.alert - (1.0f - pose.alert) * swing, 0.55f * pose.alert, -0.05f };
        at(angles, Joint::RightForearm).x = -0.2f - 1.2f * pose.alert * (1.0f - pose.attack);
        at(angles, Joint::LeftForearm).x = -0.1f;
    } else {
        const float wind = pose.attack < 0.55f ? pose.attack / 0.55f : 1.0f - (pose.attack - 0.55f) / 0.45f;
        const float strike = pose.attack >= 0.5f && pose.attack < 0.8f ? 1.0f : 0.0f;
        at(angles, Joint::LeftArm) = { -0.15f + 0.7f * swing + breath - 2.5f * wind + 1.6f * strike, 0, 0.16f };
        at(angles, Joint::RightArm) = { -0.15f - 0.7f * swing - breath - 2.5f * wind + 1.6f * strike, 0, -0.16f };
        at(angles, Joint::LeftForearm).x = -0.45f;
        at(angles, Joint::RightForearm).x = -0.45f;
    }
}

Angles poseAngles(MobKind kind, const MobPose& pose)
{
    Angles angles{};
    poseLegs(angles, pose, isHuman(kind));
    at(angles, Joint::Head) = { pose.headPitch, pose.headYaw, 0.0f };
    at(angles, Joint::Neck).x = 0.95f * pose.graze + 0.05f * std::sin(pose.walkPhase * 2.0f) * pose.walkAmount;
    if (pose.graze > 0.0f)
        at(angles, Joint::Head).x += pose.graze * (0.35f + 0.10f * std::sin(pose.time * 7.0f));
    at(angles, Joint::Tail) = { 0.06f * std::sin(pose.time * 1.3f), 0.0f, 0.18f * std::sin(pose.time * 2.1f) * (1.0f + pose.walkAmount) };
    if (kind == MobKind::Wolf) {
        const float wag = pose.collar ? 0.5f * std::sin(pose.time * 9.0f) : 0.12f * std::sin(pose.time * 2.0f);
        at(angles, Joint::Tail) = { 0.55f * pose.alert, wag, 0.0f };
        at(angles, Joint::Neck).x -= 0.15f * pose.attack;
    }
    if (kind == MobKind::Chicken) {
        const float flap = pose.airborne ? 1.1f + 0.7f * std::sin(pose.time * 38.0f) : 0.0f;
        at(angles, Joint::LeftWing).z = flap;
        at(angles, Joint::RightWing).z = -flap;
        at(angles, Joint::Neck).x += 0.25f * std::sin(pose.walkPhase * 2.0f) * pose.walkAmount;
    }
    if (kind == MobKind::Spider) {
        for (int i = 0; i < 8; ++i) {
            const float phase = pose.walkPhase * 1.6f + (((i / 2) + (i % 2)) % 2 == 0 ? 0.0f : kPi);
            const float side = i % 2 == 0 ? 1.0f : -1.0f;
            glm::vec3& leg = angles[static_cast<std::size_t>(Joint::Leg0) + static_cast<std::size_t>(i)];
            leg.y = 0.45f * pose.walkAmount * std::sin(phase);
            leg.z = side * 0.32f * pose.walkAmount * std::max(0.0f, std::cos(phase));
        }
        at(angles, Joint::Body).x = -0.3f * std::sin(kPi * std::clamp(pose.attack, 0.0f, 1.0f));
    }
    if (isHuman(kind)) {
        poseArms(angles, kind, pose);
        at(angles, Joint::Body).x = kind == MobKind::Zombie ? 0.08f : (kind == MobKind::Warden ? 0.06f : 0.0f);
        at(angles, Joint::Body).z = 0.03f * std::sin(pose.walkPhase) * pose.walkAmount;
    }
    return angles;
}

glm::quat orientation(const glm::vec3& angles)
{
    return glm::angleAxis(angles.y, glm::vec3(0, 1, 0)) * glm::angleAxis(angles.x, glm::vec3(1, 0, 0)) *
           glm::angleAxis(angles.z, glm::vec3(0, 0, 1));
}

glm::mat4 rootOf(MobKind kind, const MobPose& pose, const glm::vec3& feet)
{
    glm::mat4 root = glm::translate(glm::mat4(1.0f), feet);
    root = glm::rotate(root, 0.5f * kPi - pose.heading, glm::vec3(0, 1, 0));
    if (pose.death > 0.0f) {
        const float fall = std::min(1.0f, pose.death * 1.6f);
        const float eased = fall * fall * (3.0f - 2.0f * fall);
        const auto half = static_cast<float>(traitsOf(kind).halfWidth);
        root = glm::translate(root, glm::vec3(-half * eased, half * eased * 0.6f, 0));
        root = glm::rotate(root, 0.5f * kPi * eased, glm::vec3(0, 0, 1));
    }
    const float bob = 0.35f * std::abs(std::sin(pose.walkPhase)) * pose.walkAmount;
    root = glm::scale(root, glm::vec3(pose.scale));
    return glm::translate(root, glm::vec3(0, bob * kUnit, 0));
}
}

void appendMob(std::vector<Engine::Render::AvatarInstance>& out,
               MobKind kind,
               const MobPose& pose,
               const glm::vec3& feet,
               BlockLight light,
               std::uint32_t tint)
{
    struct Placed {
        glm::vec3 position;
        glm::quat turn;
    };
    const std::vector<Bone>& bones = bonesOf(kind);
    const Angles angles = poseAngles(kind, pose);
    const glm::mat4 root = rootOf(kind, pose, feet);
    const float unit = kUnit * pose.scale;
    const Placed base{ glm::vec3(root[3]), glm::quat_cast(glm::mat3(root) / pose.scale) };
    static thread_local std::vector<Placed> placed;
    placed.resize(bones.size());
    for (std::size_t i = 0; i < bones.size(); ++i) {
        const Bone& bone = bones[i];
        const Placed& parent = bone.parent < 0 ? base : placed[static_cast<std::size_t>(bone.parent)];
        placed[i].position = parent.position + parent.turn * (bone.pivot * unit);
        placed[i].turn = parent.turn * orientation(bone.rest) * orientation(angles[static_cast<std::size_t>(bone.joint)]);
        if ((bone.joint == Joint::Collar && !pose.collar) || (bone.joint == Joint::Wool && pose.fluff <= 0.0f))
            continue;
        const float grown = bone.parent >= 0 && bone.joint == Joint::Head && pose.scale < 0.95f ? 1.35f : 1.0f;
        Engine::Render::AvatarInstance instance;
        const glm::quat& turn = placed[i].turn;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = placed[i].position + turn * (bone.min * unit * grown);
        instance.scale = unit * grown;
        instance.size = bone.size;
        instance.base = { static_cast<float>(i) * 3.0f, static_cast<float>(i) * 5.0f + 1.0f, static_cast<float>(i) * 7.0f + 2.0f };
        instance.skyLight = light.sky;
        instance.blockLight = light.block;
        instance.tilesLow = packTiles(bone.faces, 0);
        instance.tilesHigh = packTiles(bone.faces, 4);
        instance.tint = tint;
        instance.form = Engine::Render::softForm(instance.size, 0.20f, 1.3f);
        out.push_back(instance);
    }
}
}

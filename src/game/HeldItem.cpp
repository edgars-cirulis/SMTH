#include "HeldItem.hpp"

#include "engine/voxel/BlockShapes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <span>

namespace Game {
namespace {
constexpr float kRaiseSeconds = 0.13f;
constexpr float kUnit = kArmSize / 16.0f;
constexpr float kEnlarged = 1.45f;
constexpr float kBlockSize = 0.060f;
constexpr float kLightAside = 0.35f;
constexpr float kLightAhead = 0.30f;
constexpr float kPi = std::numbers::pi_v<float>;
constexpr glm::vec3 kX{ 1.0f, 0.0f, 0.0f };
constexpr glm::vec3 kY{ 0.0f, 1.0f, 0.0f };
constexpr glm::vec3 kZ{ 0.0f, 0.0f, 1.0f };
constexpr glm::vec3 kRightElbow{ 0.215f, -0.265f, -0.055f };
constexpr glm::vec3 kLeftElbow{ -0.215f, -0.275f, -0.060f };
constexpr glm::vec3 kLowered{ 0.02f, -0.16f, 0.02f };

struct Frame {
    glm::vec3 move{ 0.0f };
    glm::vec3 turn{ 0.0f };

    Frame& operator+=(const Frame& other)
    {
        move += other.move;
        turn += other.turn;
        return *this;
    }
};

Frame operator*(const Frame& frame, float share)
{
    return { frame.move * share, frame.turn * share };
}

struct Key {
    float at;
    Frame frame;
};

constexpr std::array<Key, 5> kPunch{ { { 0.0f, {} },
                                       { 0.18f, { { 0.012f, -0.006f, 0.035f }, { 0.10f, -0.10f, 0.0f } } },
                                       { 0.42f, { { -0.085f, 0.050f, -0.110f }, { -0.05f, 0.22f, 0.25f } } },
                                       { 0.55f, { { -0.080f, 0.046f, -0.100f }, { -0.05f, 0.20f, 0.22f } } },
                                       { 1.0f, {} } } };
constexpr std::array<Key, 3> kPlace{ { { 0.0f, {} }, { 0.35f, { { -0.035f, 0.030f, -0.065f }, { -0.30f, 0.10f, 0.0f } } }, { 1.0f, {} } } };
constexpr std::array<Key, 5> kChop{ { { 0.0f, {} },
                                      { 0.24f, { { 0.012f, 0.060f, 0.020f }, { 0.55f, 0.0f, -0.12f } } },
                                      { 0.46f, { { -0.045f, 0.000f, -0.075f }, { -0.95f, 0.10f, 0.22f } } },
                                      { 0.60f, { { -0.050f, -0.022f, -0.072f }, { -1.12f, 0.10f, 0.24f } } },
                                      { 1.0f, {} } } };
constexpr std::array<Key, 5> kSlashLeft{ { { 0.0f, {} },
                                           { 0.22f, { { 0.045f, 0.040f, 0.010f }, { -0.10f, -0.30f, -0.75f } } },
                                           { 0.46f, { { -0.135f, 0.006f, -0.070f }, { -0.85f, 0.35f, 1.15f } } },
                                           { 0.62f, { { -0.165f, -0.020f, -0.040f }, { -0.70f, 0.50f, 1.45f } } },
                                           { 1.0f, {} } } };
constexpr std::array<Key, 5> kSlashRight{ { { 0.0f, {} },
                                            { 0.24f, { { -0.150f, 0.030f, -0.030f }, { -0.45f, 0.45f, 1.35f } } },
                                            { 0.48f, { { 0.010f, 0.004f, -0.080f }, { -0.95f, -0.10f, -0.55f } } },
                                            { 0.62f, { { 0.050f, -0.010f, -0.040f }, { -0.75f, -0.35f, -0.95f } } },
                                            { 1.0f, {} } } };
constexpr std::array<Key, 5> kStab{ { { 0.0f, {} },
                                      { 0.24f, { { 0.010f, 0.012f, 0.050f }, { -0.95f, 0.05f, 0.10f } } },
                                      { 0.45f, { { -0.075f, 0.040f, -0.130f }, { -1.32f, 0.16f, 0.12f } } },
                                      { 0.58f, { { -0.072f, 0.036f, -0.120f }, { -1.30f, 0.16f, 0.12f } } },
                                      { 1.0f, {} } } };
constexpr std::array<Key, 5> kSweep{ { { 0.0f, {} },
                                       { 0.30f, { { 0.075f, 0.050f, 0.020f }, { -0.30f, -0.45f, -1.20f } } },
                                       { 0.52f, { { -0.120f, 0.020f, -0.085f }, { -1.10f, 0.30f, 1.20f } } },
                                       { 0.68f, { { -0.190f, -0.010f, -0.040f }, { -0.85f, 0.60f, 1.75f } } },
                                       { 1.0f, {} } } };
constexpr std::array<Key, 5> kSmash{ { { 0.0f, {} },
                                       { 0.34f, { { -0.030f, 0.110f, 0.020f }, { 0.85f, 0.05f, 0.05f } } },
                                       { 0.54f, { { -0.065f, -0.010f, -0.110f }, { -1.25f, 0.10f, 0.15f } } },
                                       { 0.70f, { { -0.065f, -0.050f, -0.100f }, { -1.45f, 0.10f, 0.15f } } },
                                       { 1.0f, {} } } };
constexpr Frame kToolGuard{ { -0.105f, 0.048f, -0.020f }, { -0.28f, 0.35f, 1.12f } };
constexpr Frame kFistGuard{ { -0.070f, 0.085f, 0.010f }, { 0.75f, 0.25f, 0.35f } };
constexpr Frame kSprinting{ { 0.010f, -0.034f, 0.018f }, { -0.42f, 0.14f, 0.10f } };

std::span<const Key> keysOf(SwingStyle style)
{
    switch (style) {
        case SwingStyle::Punch:
            return kPunch;
        case SwingStyle::Place:
            return kPlace;
        case SwingStyle::Chop:
            return kChop;
        case SwingStyle::SlashLeft:
            return kSlashLeft;
        case SwingStyle::SlashRight:
            return kSlashRight;
        case SwingStyle::Stab:
            return kStab;
        case SwingStyle::Sweep:
            return kSweep;
        case SwingStyle::Smash:
            return kSmash;
    }
    return kChop;
}

Frame frameAt(std::span<const Key> keys, float progress)
{
    for (std::size_t i = 1; i < keys.size(); ++i) {
        if (progress > keys[i].at)
            continue;
        const float share = (progress - keys[i - 1].at) / (keys[i].at - keys[i - 1].at);
        const float eased = i == 2 ? 1.0f - (1.0f - share) * (1.0f - share) : share * share * (3.0f - 2.0f * share);
        Frame frame = keys[i - 1].frame * (1.0f - eased);
        frame += keys[i].frame * eased;
        return frame;
    }
    return {};
}

glm::quat turnOf(const glm::vec3& angles)
{
    return glm::angleAxis(angles.y, kY) * glm::angleAxis(angles.x, kX) * glm::angleAxis(angles.z, kZ);
}

float gripAlong(ItemLook look)
{
    switch (look) {
        case ItemLook::Sword:
        case ItemLook::Dagger:
            return -6.6f;
        case ItemLook::Greatsword:
            return -8.2f;
        case ItemLook::Staff:
            return -2.6f;
        case ItemLook::Shovel:
            return -4.8f;
        default:
            return -4.4f;
    }
}

glm::quat handFrom(const glm::vec3& across, const glm::vec3& towardsElbow)
{
    const glm::vec3 x = glm::normalize(across);
    const glm::vec3 z = glm::normalize(towardsElbow - x * glm::dot(towardsElbow, x));
    return glm::quat_cast(glm::mat3(x, glm::cross(z, x), z));
}

bool carriesTorch(ItemId id)
{
    return isBlockItem(id) && Engine::Voxel::blockDefinition(id).shape == Engine::Voxel::BlockShape::Torch;
}

struct Stance {
    glm::vec3 grip;
    glm::quat turn;
    float size;
};

Stance toolStance()
{
    return { { 0.112f, -0.090f, -0.205f },
             glm::angleAxis(-0.34f, kX) * glm::angleAxis(0.20f, kZ) * glm::angleAxis(0.5f * kPi + 0.12f, kY),
             0.150f };
}
}

void HeldItem::Slot::update(float seconds, ItemId wanted)
{
    if (wanted != shown) {
        raised -= seconds / kRaiseSeconds;
        if (raised <= 0.0f)
            shown = wanted;
    } else {
        raised += seconds / kRaiseSeconds;
    }
    raised = std::clamp(raised, 0.0f, 1.0f);
}

void HeldItem::update(float seconds, ItemId selected, ItemId shieldWanted)
{
    main.update(seconds, selected);
    shield.update(seconds, shieldWanted);
}

HeldItem::Hold HeldItem::hold(const HandMotion& motion) const
{
    const bool bare = main.shown == kNoItem;
    const Grip grip = bare ? Grip::Flat : itemModel(main.shown).grip;
    const float breath = std::sin(motion.seconds * 1.7f);
    const float hidden = 1.0f - main.raised * main.raised * (3.0f - 2.0f * main.raised);

    Frame frame = frameAt(keysOf(motion.style), std::clamp(motion.swing, 0.0f, 1.0f));
    if (motion.charge > 0.0f) {
        const Key& ready = keysOf(motion.style)[1];
        const float tremor = motion.charge >= 1.0f ? 0.0016f * std::sin(motion.seconds * 41.0f) : 0.0f;
        frame += ready.frame * (0.55f + 0.55f * motion.charge) * std::min(motion.charge * 5.0f, 1.0f);
        frame.move.x += tremor;
    }
    frame += (grip == Grip::Tool ? kToolGuard : kFistGuard) * (shield.shown == kNoItem ? motion.guard : 0.0f);
    frame += kSprinting * motion.sprint;
    frame.move += glm::vec3(motion.stride.x, motion.stride.y - 0.030f * motion.landing + 0.0014f * breath, 0.0f);
    frame.move += glm::vec3(-0.050f * motion.lag.x, 0.045f * motion.lag.y, 0.0f);
    frame.turn += glm::vec3(0.30f * motion.lag.y, -0.36f * motion.lag.x, 0.18f * motion.lag.x);
    frame.move += kLowered * hidden;
    frame.turn.x -= 0.5f * hidden;

    const glm::quat turned = turnOf(frame.turn);
    const auto placed = [&](glm::vec3 at) {
        at += frame.move;
        return glm::vec3(at.x * motion.spread, at.y * motion.spread, at.z);
    };
    const glm::vec3 widen(motion.spread, motion.spread, 1.0f);

    Hold out;
    out.right.elbow = (kRightElbow + 0.45f * frame.move) * widen;
    if (grip == Grip::Tool) {
        const Stance stance = toolStance();
        const glm::vec3 at = placed(stance.grip);
        const glm::quat turn = turned * stance.turn;
        const glm::vec3 axis = turn * kY;
        const float along = gripAlong(itemDefinition(main.shown).look);
        out.item = { at - axis * (along * stance.size / 16.0f), turn, stance.size };
        out.right.hand = handFrom(-axis, out.right.elbow - at);
        out.right.wrist = at - out.right.hand * (kPalmGrip * kUnit);
        out.right.fingers = kGripping;
        if (itemDefinition(main.shown).look == ItemLook::Greatsword) {
            const glm::vec3 lower = at - axis * (3.4f * stance.size / 16.0f);
            Arm left;
            left.left = true;
            left.elbow = (kLeftElbow + 0.45f * frame.move) * widen;
            left.hand = handFrom(axis, left.elbow - lower);
            left.wrist = lower - left.hand * (glm::vec3(-kPalmGrip.x, kPalmGrip.y, kPalmGrip.z) * kUnit);
            left.fingers = kGripping;
            out.left = left;
        }
        return out;
    }
    if (grip == Grip::Bow) {
        const float pull = std::min(1.0f, motion.drawing);
        const float aim = motion.drawing > 0.0f ? 0.35f + 0.65f * pull : 0.0f;
        const float tremor = pull >= 1.0f ? 0.0010f * std::sin(motion.seconds * 47.0f) : 0.0f;
        const glm::vec3 at = placed(glm::mix(glm::vec3(-0.085f, -0.075f, -0.215f), glm::vec3(-0.034f + tremor, -0.040f, -0.262f), aim));
        const glm::quat turn = turned * glm::slerp(glm::angleAxis(-0.55f, kZ) * glm::angleAxis(0.5f * kPi - 0.45f, kY),
                                                   glm::angleAxis(-0.10f, kZ) * glm::angleAxis(0.5f * kPi - 0.04f, kY), aim);
        constexpr float kBowSize = 0.172f;
        out.item = { at - turn * (glm::vec3(3.2f, 0.0f, 0.0f) * kBowSize / 16.0f), turn, kBowSize };
        Arm left;
        left.left = true;
        left.elbow = (kLeftElbow + 0.45f * frame.move) * widen;
        const glm::vec3 axis = turn * kY;
        left.hand = handFrom(axis, left.elbow - at);
        left.wrist = at - left.hand * (glm::vec3(-kPalmGrip.x, kPalmGrip.y, kPalmGrip.z) * kUnit);
        left.fingers = kGripping;
        out.left = left;
        const glm::vec3 nock = out.item.centre + turn * (glm::vec3(-0.6f - 4.6f * pull, 0.0f, 0.0f) * kBowSize / 16.0f);
        const glm::vec3 idle = placed({ 0.150f, -0.150f, -0.200f });
        const float reach = std::min(1.0f, motion.drawing * 6.0f);
        out.right.hand =
            glm::slerp(glm::angleAxis(0.30f, kY) * glm::angleAxis(0.40f, kX), handFrom(-axis, glm::vec3(1.0f, -0.45f, 0.10f)), reach);
        const glm::vec3 pinch = nock - out.right.hand * (glm::vec3(-1.2f, -2.9f, -9.4f) * kUnit);
        out.right.wrist = glm::mix(idle, pinch, reach);
        out.right.fingers = blend(kRelaxedHand, kPinching, reach);
        return out;
    }

    glm::vec3 at;
    glm::quat turn;
    if (bare) {
        at = placed({ 0.122f, -0.104f, -0.205f });
        out.right.hand = turned * glm::angleAxis(0.38f, kY) * glm::angleAxis(0.44f, kX) * glm::angleAxis(-0.35f, kZ);
        out.right.wrist = at;
        const float closing = motion.style == SwingStyle::Punch && motion.swing > 0.0f
                                  ? std::min(1.0f, 8.0f * std::min(motion.swing, 1.0f - motion.swing))
                                  : 0.0f;
        out.right.fingers = blend(kRelaxedHand, kFist, std::max(closing, motion.guard));
        for (std::size_t i = 0; i < out.right.fingers.curl.size(); ++i)
            out.right.fingers.curl[i] += 0.03f * std::sin(motion.seconds * 1.3f + 0.7f * static_cast<float>(i));
        out.item = { at, out.right.hand, kArmSize };
        if (motion.guard > 0.0f && shield.shown == kNoItem) {
            Arm left;
            left.left = true;
            left.elbow = kLeftElbow * widen;
            left.wrist = glm::mix(glm::vec3(-0.16f, -0.24f, -0.17f), glm::vec3(-0.066f, -0.050f, -0.215f), motion.guard) * widen;
            left.hand = glm::angleAxis(-0.55f, kY) * glm::angleAxis(1.05f, kX) * glm::angleAxis(0.35f, kZ);
            left.fingers = kFist;
            out.left = left;
        }
        return out;
    }
    if (carriesTorch(main.shown)) {
        constexpr float kTorchSize = 0.175f;
        at = placed({ 0.118f, -0.092f, -0.215f });
        turn = turned * glm::angleAxis(-0.16f, kX) * glm::angleAxis(0.16f, kZ) * glm::angleAxis(0.6f, kY);
        const glm::vec3 axis = turn * kY;
        out.item = { at + axis * (5.6f * kTorchSize / 16.0f), turn, kTorchSize };
        out.right.hand = handFrom(-axis, out.right.elbow - at);
        out.right.wrist = at - out.right.hand * (kPalmGrip * kUnit);
        out.right.fingers = kGripping;
        return out;
    }
    if (isBlockItem(main.shown) && Engine::Voxel::blockDefinition(main.shown).shape == Engine::Voxel::BlockShape::Lantern) {
        constexpr float kLanternSize = 0.160f;
        const float swing = 0.10f * std::sin(motion.seconds * 1.9f) + 1.4f * motion.stride.x;
        at = placed({ 0.116f, -0.040f, -0.215f });
        turn = glm::angleAxis(swing - 0.5f * motion.lag.x, kZ) * glm::angleAxis(0.5f, kY);
        out.item = { at + turn * glm::vec3(0.0f, -4.6f * kLanternSize / 16.0f, 0.0f), turn, kLanternSize };
        out.right.hand = handFrom(glm::vec3(-0.9f, 0.0f, 0.25f), out.right.elbow - at);
        out.right.wrist = at - out.right.hand * (kPalmGrip * kUnit);
        out.right.fingers = kGripping;
        return out;
    }
    if (grip == Grip::Block) {
        at = placed({ 0.112f, -0.074f, -0.205f });
        turn = turned * glm::angleAxis(0.06f, kX) * glm::angleAxis(0.25f * kPi, kY);
        out.item = { at, turn, kBlockSize };
        const glm::vec3 elbow = out.right.elbow - at;
        const glm::vec3 back = glm::normalize(turned * glm::vec3(0.55f, -0.80f, 0.12f));
        out.right.hand = handFrom(glm::cross(back, glm::normalize(elbow)), elbow);
        const float half = 0.46f * kBlockSize / kUnit;
        out.right.wrist = at - out.right.hand * (glm::vec3(0.2f, -half - 1.5f, -6.8f) * kUnit);
        out.right.fingers = kCradling;
        return out;
    }
    at = placed({ 0.090f, -0.066f, -0.205f });
    turn = turned * glm::angleAxis(-0.42f, kY) * glm::angleAxis(0.20f, kX);
    if (motion.eating > 0.0f) {
        const float close = std::min(1.0f, motion.eating * 8.0f);
        const float chew = 0.006f * std::abs(std::sin(motion.seconds * 17.0f)) * close;
        at = glm::mix(at, glm::vec3(0.014f, -0.066f + chew, -0.170f) * widen, close);
        turn = glm::angleAxis(0.5f * close, kX) * turn;
        out.right.elbow = glm::mix(out.right.elbow, glm::vec3(0.17f, -0.27f, -0.05f) * widen, close);
    }
    constexpr float kFlatSize = 0.066f;
    out.item = { at, turn, kFlatSize };
    out.right.hand = handFrom(turned * glm::vec3(0.62f, -0.55f, -0.30f), out.right.elbow - at);
    out.right.wrist = at - out.right.hand * (glm::vec3(-3.6f, -3.2f, -10.2f) * kUnit);
    out.right.fingers = kPinching;
    return out;
}

std::optional<Engine::Render::Lamp> HeldItem::lamp(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const
{
    using namespace Engine::Voxel;
    if (!isBlockItem(main.shown))
        return std::nullopt;
    const BlockShape shape = blockDefinition(main.shown).shape;
    if (shape != BlockShape::Torch && shape != BlockShape::Lantern)
        return std::nullopt;
    const glm::mat3 camera(eye.right(), eye.up(), -eye.forward());
    const ItemPlacement held = hold(motion).item;
    const Box body = *shapeBoxes(main.shown, BoxKind::Visual).begin();
    const bool burning = shape == BlockShape::Torch;
    const float height = burning ? float(body.y1) : 0.5f * float(body.y0 + body.y1);
    const glm::vec3 wick = glm::vec3(0.5f * float(body.x0 + body.x1), height, 0.5f * float(body.z0 + body.z1)) / 16.0f - 0.5f;
    return Engine::Render::Lamp{ .position = glm::vec3(eye.position - origin) + eye.right() * kLightAside + eye.forward() * kLightAhead,
                                 .burning = burning,
                                 .carried = true,
                                 .carriedFlame = glm::vec3(eye.position - origin) +
                                                 camera * (kEnlarged * (held.centre + held.turn * (wick * held.size))),
                                 .carriedScale = kEnlarged * held.size };
}

void HeldItem::appendBow(std::vector<Engine::Render::AvatarInstance>& out,
                         const ItemPlacement& placed,
                         const HandMotion& motion,
                         BlockLight light) const
{
    const float unit = placed.size / 16.0f;
    const float pull = std::min(1.0f, motion.drawing);
    const glm::vec3 nock(-0.6f - 4.6f * pull, 0.0f, 0.0f);
    static thread_local ItemModel strung;
    strung = itemModel(main.shown);
    ModelPart cord = strung.parts.back();
    strung.parts.pop_back();
    for (const float side : { -1.0f, 1.0f }) {
        const glm::vec3 tip(-0.6f, side * 8.0f, 0.0f);
        const glm::vec3 along = tip - nock;
        cord.centre = 0.5f * (tip + nock);
        cord.size = { 0.26f, glm::length(along), 0.26f };
        cord.turn = glm::angleAxis(std::atan2(-along.x, along.y), kZ);
        strung.parts.push_back(cord);
    }
    appendItem(out, strung, placed, light);
    if (motion.drawing <= 0.0f)
        return;
    const glm::quat along = placed.turn * glm::angleAxis(-0.5f * kPi, kZ);
    constexpr float kArrowSize = 0.172f;
    appendItem(out, itemModel(Items::Arrow),
               { placed.centre + placed.turn * (nock * unit + glm::vec3(6.6f * kArrowSize / 16.0f, 0.0f, 0.0f)), along, kArrowSize },
               light);
}

void HeldItem::append(std::vector<Engine::Render::AvatarInstance>& out,
                      const Pose& eye,
                      const glm::dvec3& origin,
                      const HandMotion& motion,
                      BlockLight light) const
{
    const ItemPlacement view{ glm::vec3(eye.position - origin), glm::quat_cast(glm::mat3(eye.right(), eye.up(), -eye.forward())),
                              kEnlarged * kArmSize };
    const auto shown = [&view](const ItemPlacement& at) {
        return ItemPlacement{ view.centre + view.turn * (kEnlarged * at.centre), view.turn * at.turn, kEnlarged * at.size };
    };
    const std::size_t first = out.size();
    const auto inFront = [&out, first, &view, &eye] {
        const auto depth = [&view, forward = eye.forward()](const Engine::Render::AvatarInstance& part) {
            const glm::quat turn(part.rotation.w, part.rotation.x, part.rotation.y, part.rotation.z);
            return glm::dot(part.position + turn * (part.size * (0.5f * part.scale)) - view.centre, forward);
        };
        std::sort(out.begin() + static_cast<std::ptrdiff_t>(first), out.end(),
                  [&depth](const auto& a, const auto& b) { return depth(a) < depth(b); });
        for (std::size_t i = first; i < out.size(); ++i)
            out[i].form |= Engine::Render::kInFrontForm;
    };
    const Hold held = hold(motion);
    appendArm(out, held.right, view, light);
    if (held.left && shield.shown == kNoItem)
        appendArm(out, *held.left, view, light);
    if (main.shown != kNoItem && itemModel(main.shown).grip == Grip::Bow) {
        appendBow(out, shown(held.item), motion, light);
        inFront();
        return;
    }
    if (main.shown != kNoItem)
        appendItem(out, itemModel(main.shown), shown(held.item), light);
    if (shield.shown == kNoItem) {
        inFront();
        return;
    }
    const float up = motion.guard;
    const float hidden = 1.0f - shield.raised;
    glm::vec3 at = glm::mix(glm::vec3(-0.172f, -0.182f, -0.215f), glm::vec3(-0.052f, -0.040f, -0.225f), up) + kLowered * hidden;
    at += glm::vec3(motion.stride.x - 0.05f * motion.lag.x, motion.stride.y + 0.045f * motion.lag.y - 0.03f * motion.landing, 0.0f);
    at = glm::vec3(at.x * motion.spread, at.y * motion.spread, at.z);
    const glm::quat turn =
        glm::angleAxis(0.45f - 0.40f * up, kY) * glm::angleAxis(-0.12f + 0.05f * up, kX) * glm::angleAxis(0.22f - 0.18f * up, kZ);
    appendItem(out, itemModel(shield.shown), shown({ at, turn, 0.150f }), light);
    Arm left;
    left.left = true;
    left.elbow = kLeftElbow * glm::vec3(motion.spread, motion.spread, 1.0f);
    left.wrist = at + turn * glm::vec3(-0.004f, -0.004f, 0.034f);
    left.hand = handFrom(turn * kY, turn * glm::vec3(-0.8f, -0.3f, 0.3f));
    left.fingers = kFist;
    appendArm(out, left, view, light);
    inFront();
}

void HeldItem::appendInHand(std::vector<Engine::Render::AvatarInstance>& out,
                            const Engine::Render::AvatarInstance& hand,
                            BlockLight light) const
{
    if (main.shown == kNoItem)
        return;
    const glm::quat arm(hand.rotation.w, hand.rotation.x, hand.rotation.y, hand.rotation.z);
    const glm::vec3 palm = hand.position + arm * (hand.size * (0.5f * hand.scale));
    const ItemModel& model = itemModel(main.shown);
    ItemPlacement placed{ .centre = palm };
    switch (model.grip) {
        case Grip::Tool:
            placed.turn = arm * glm::angleAxis(0.42f * kPi, kX) * glm::angleAxis(0.5f * kPi, kY);
            placed.size = 0.80f;
            placed.centre += placed.turn * glm::vec3(0.0f, 0.26f, 0.0f);
            break;
        case Grip::Bow:
            placed.turn = arm * glm::angleAxis(0.5f * kPi, kX) * glm::angleAxis(-0.5f * kPi, kY);
            placed.size = 0.80f;
            break;
        case Grip::Flat:
            placed.turn = arm * glm::angleAxis(0.35f * kPi, kX);
            placed.size = 0.34f;
            placed.centre += arm * glm::vec3(0.0f, -0.06f, 0.12f);
            break;
        case Grip::Block:
            placed.turn = arm * glm::angleAxis(0.25f * kPi, kY);
            placed.size = 0.30f;
            placed.centre += arm * glm::vec3(0.0f, -0.08f, 0.16f);
            break;
    }
    appendItem(out, model, placed, light);
}

void HeldItem::appendShield(std::vector<Engine::Render::AvatarInstance>& out,
                            const Engine::Render::AvatarInstance& forearm,
                            BlockLight light) const
{
    if (shield.shown == kNoItem)
        return;
    const glm::quat arm(forearm.rotation.w, forearm.rotation.x, forearm.rotation.y, forearm.rotation.z);
    const glm::vec3 middle = forearm.position + arm * (forearm.size * (0.5f * forearm.scale));
    appendItem(out, itemModel(shield.shown),
               { middle + arm * glm::vec3(-0.13f, -0.03f, 0.0f), arm * glm::angleAxis(0.5f * kPi, kY), 0.72f }, light);
}
}

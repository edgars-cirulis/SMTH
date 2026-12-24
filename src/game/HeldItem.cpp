#include "HeldItem.hpp"

#include "engine/voxel/BlockShapes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kRaiseSeconds = 0.12f;
constexpr float kBlockSize = 0.058f;
constexpr float kLoweredBy = 0.10f;
constexpr float kLightAside = 0.35f;
constexpr float kLightAhead = 0.30f;
constexpr float kPi = std::numbers::pi_v<float>;
constexpr glm::vec3 kX{ 1.0f, 0.0f, 0.0f };
constexpr glm::vec3 kY{ 0.0f, 1.0f, 0.0f };
constexpr glm::vec3 kZ{ 0.0f, 0.0f, 1.0f };

struct Stance {
    glm::vec3 rest;
    glm::quat turn;
    float size;
};

Stance stanceOf(Grip grip)
{
    switch (grip) {
        case Grip::Tool:
            return { { 0.132f, -0.066f, 0.200f },
                     glm::angleAxis(-0.55f, kX) * glm::angleAxis(0.16f, kZ) * glm::angleAxis(0.5f * kPi + 0.12f, kY),
                     0.118f };
        case Grip::Bow:
            return { { 0.105f, -0.050f, 0.200f }, glm::angleAxis(-0.16f, kZ) * glm::angleAxis(0.5f * kPi - 0.25f, kY), 0.125f };
        case Grip::Flat:
            return { { 0.112f, -0.070f, 0.180f }, glm::angleAxis(-0.42f, kY) * glm::angleAxis(0.20f, kX), 0.072f };
        case Grip::Block:
            break;
    }
    return { { 0.126f, -0.088f, 0.180f }, glm::angleAxis(0.25f * kPi, kY), kBlockSize };
}

constexpr Stance kBareStance{ { 0.146f, -0.112f, 0.180f }, { 1.0f, 0.0f, 0.0f, 0.0f }, 0.115f };

const ItemModel& bareHand()
{
    static const ItemModel model = [] {
        using Engine::Voxel::BlockTile;
        const auto part = [](glm::vec3 centre, glm::vec3 size, BlockTile tile) {
            ModelPart made{ .centre = centre, .size = size };
            made.tiles.fill(tile);
            return made;
        };
        ItemModel hand;
        hand.parts = { part({ 0.0f, 0.0f, -8.2f }, { 6.4f, 4.6f, 5.4f }, BlockTile::AvatarSkin),
                       part({ -3.9f, 0.8f, -6.4f }, { 1.8f, 2.0f, 4.0f }, BlockTile::AvatarSkin),
                       part({ 0.0f, 0.0f, -2.0f }, { 5.4f, 4.8f, 8.0f }, BlockTile::AvatarSkin),
                       part({ 0.0f, 0.0f, 14.0f }, { 7.4f, 6.8f, 26.0f }, BlockTile::AvatarShirt) };
        return hand;
    }();
    return model;
}

float hitAmount(float swing)
{
    return std::sin(kPi * std::sqrt(std::clamp(swing, 0.0f, 1.0f)));
}
}

void HeldItem::update(float seconds, ItemId selected)
{
    if (selected != shown) {
        raised -= seconds / kRaiseSeconds;
        if (raised <= 0.0f)
            shown = selected;
    } else {
        raised += seconds / kRaiseSeconds;
    }
    raised = std::clamp(raised, 0.0f, 1.0f);
}

ItemPlacement HeldItem::place(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const
{
    const glm::mat3 camera(eye.right(), eye.up(), -eye.forward());
    const bool bare = shown == kNoItem;
    const Grip grip = bare ? Grip::Flat : itemModel(shown).grip;
    const Stance stance = bare ? kBareStance : stanceOf(grip);
    const float hit = hitAmount(motion.swing);
    glm::vec3 offset =
        stance.rest + glm::vec3(motion.sway.x - 0.045f * hit,
                                motion.sway.y + 0.022f * std::sin(2.0f * kPi * motion.swing) - kLoweredBy * (1.0f - raised), 0.03f * hit);
    glm::quat turn = glm::angleAxis(-(grip == Grip::Tool ? 1.05f : 0.5f) * hit, kX) * stance.turn;
    if (motion.eating > 0.0f) {
        const float close = std::min(1.0f, motion.eating * 8.0f);
        const float chew = 0.006f * std::abs(std::sin(motion.seconds * 17.0f)) * close;
        offset = glm::mix(offset, glm::vec3(0.012f, -0.062f + chew, 0.155f), close);
        turn = glm::angleAxis(0.5f * close, kX) * turn;
    }
    if (motion.drawing > 0.0f && grip == Grip::Bow) {
        const float pull = std::min(1.0f, motion.drawing);
        const float tremor = pull >= 1.0f ? 0.0012f * std::sin(motion.seconds * 47.0f) : 0.0f;
        offset = glm::mix(offset, glm::vec3(0.045f + tremor, -0.030f, 0.185f), 0.35f + 0.65f * pull);
        turn = glm::angleAxis(0.12f * pull, kZ) * turn;
    }
    offset.x *= motion.spread;
    offset.y *= motion.spread;
    if (bare) {
        offset.z += 0.055f * hit;
        turn = glm::angleAxis(0.34f + 0.25f * hit, kY) * glm::angleAxis(0.42f - 0.35f * hit, kX) * glm::angleAxis(-0.25f, kZ);
    }
    return { .centre = glm::vec3(eye.position - origin) + camera * glm::vec3(offset.x, offset.y, -offset.z),
             .turn = glm::quat_cast(camera) * turn,
             .size = stance.size };
}

std::optional<Engine::Render::Lamp> HeldItem::lamp(const Pose& eye, const glm::dvec3& origin, const HandMotion& motion) const
{
    using namespace Engine::Voxel;
    if (!isBlockItem(shown))
        return std::nullopt;
    const BlockShape shape = blockDefinition(shown).shape;
    if (shape != BlockShape::Torch && shape != BlockShape::Lantern)
        return std::nullopt;
    const ItemPlacement placed = place(eye, origin, motion);
    const Box body = *shapeBoxes(shown, BoxKind::Visual).begin();
    const bool burning = shape == BlockShape::Torch;
    const float height = burning ? float(body.y1) : 0.5f * float(body.y0 + body.y1);
    const glm::vec3 wick = glm::vec3(0.5f * float(body.x0 + body.x1), height, 0.5f * float(body.z0 + body.z1)) / 16.0f - 0.5f;
    return Engine::Render::Lamp{ .position = glm::vec3(eye.position - origin) + eye.right() * kLightAside + eye.forward() * kLightAhead,
                                 .burning = burning,
                                 .carried = true,
                                 .carriedFlame = placed.centre + placed.turn * (wick * placed.size),
                                 .carriedScale = placed.size };
}

void HeldItem::append(std::vector<Engine::Render::AvatarInstance>& out,
                      const Pose& eye,
                      const glm::dvec3& origin,
                      const HandMotion& motion,
                      BlockLight light) const
{
    const ItemPlacement placed = place(eye, origin, motion);
    if (shown == kNoItem) {
        appendItem(out, bareHand(), placed, light);
        return;
    }
    appendItem(out, itemModel(shown), placed, light);
    if (motion.drawing <= 0.0f || itemModel(shown).grip != Grip::Bow)
        return;
    const glm::vec3 forward = eye.forward();
    const float pull = std::min(1.0f, motion.drawing);
    const glm::vec3 up = eye.up();
    const glm::quat along = glm::quat_cast(glm::mat3(eye.right(), forward, up));
    appendItem(out, itemModel(Items::Arrow), { placed.centre - forward * (0.05f * pull - 0.03f) - eye.right() * 0.004f, along, 0.115f },
               light);
}

void HeldItem::appendInHand(std::vector<Engine::Render::AvatarInstance>& out,
                            const Engine::Render::AvatarInstance& hand,
                            BlockLight light) const
{
    if (shown == kNoItem)
        return;
    const glm::quat arm(hand.rotation.w, hand.rotation.x, hand.rotation.y, hand.rotation.z);
    const glm::vec3 palm = hand.position + arm * (hand.size * (0.5f * hand.scale));
    const ItemModel& model = itemModel(shown);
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
}

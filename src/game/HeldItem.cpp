#include "HeldItem.hpp"

#include "engine/voxel/BlockShapes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kRaiseSeconds = 0.12f;
constexpr float kSize = 0.058f;
constexpr glm::vec3 kRest{ 0.126f, -0.088f, 0.180f };
constexpr float kLoweredBy = 0.10f;
constexpr float kLightAside = 0.35f;
constexpr float kLightAhead = 0.30f;
constexpr float kPi = std::numbers::pi_v<float>;
}

void HeldItem::update(float seconds, Engine::Voxel::BlockId selected)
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

HeldItem::Placement HeldItem::place(const Pose& eye, const glm::dvec3& origin, float swing, const glm::vec2& sway) const
{
    const glm::mat3 camera(eye.right(), eye.up(), -eye.forward());
    const float hit = std::sin(kPi * std::sqrt(std::clamp(swing, 0.0f, 1.0f)));
    const glm::vec3 offset = kRest + glm::vec3(sway.x - 0.045f * hit,
                                               sway.y + 0.022f * std::sin(2.0f * kPi * swing) - kLoweredBy * (1.0f - raised), 0.03f * hit);
    return { .centre = glm::vec3(eye.position - origin) + camera * glm::vec3(offset.x, offset.y, -offset.z),
             .turn = glm::quat_cast(camera) * glm::angleAxis(-0.5f * hit, glm::vec3(1.0f, 0.0f, 0.0f)) *
                     glm::angleAxis(0.25f * kPi, glm::vec3(0.0f, 1.0f, 0.0f)) };
}

std::optional<Engine::Render::Lamp> HeldItem::lamp(const Pose& eye, const glm::dvec3& origin, float swing, const glm::vec2& sway) const
{
    using namespace Engine::Voxel;
    const BlockShape shape = blockDefinition(shown).shape;
    if (shape != BlockShape::Torch && shape != BlockShape::Lantern)
        return std::nullopt;
    const Placement placed = place(eye, origin, swing, sway);
    const Box body = *shapeBoxes(shown, BoxKind::Visual).begin();
    const bool burning = shape == BlockShape::Torch;
    const float height = burning ? float(body.y1) : 0.5f * float(body.y0 + body.y1);
    const glm::vec3 wick = glm::vec3(0.5f * float(body.x0 + body.x1), height, 0.5f * float(body.z0 + body.z1)) / 16.0f - 0.5f;
    return Engine::Render::Lamp{ .position = glm::vec3(eye.position - origin) + eye.right() * kLightAside + eye.forward() * kLightAhead,
                                 .burning = burning,
                                 .carried = true,
                                 .carriedFlame = placed.centre + placed.turn * (wick * kSize),
                                 .carriedScale = kSize };
}

void HeldItem::append(std::vector<Engine::Render::AvatarInstance>& out,
                      const Pose& eye,
                      const glm::dvec3& origin,
                      float swing,
                      const glm::vec2& sway,
                      BlockLight light) const
{
    using namespace Engine::Voxel;
    const BlockDefinition& block = blockDefinition(shown);
    if (shown == Air || block.plant || isWater(shown))
        return;

    const Placement placed = place(eye, origin, swing, sway);
    const glm::vec3 centre = placed.centre;
    const glm::quat turn = placed.turn;
    const auto tiles = [&](int first) {
        const std::array<BlockTile, 8> faces{ block.side, block.side, block.bottom, block.top,
                                              block.side, block.side, block.side,   block.side };
        std::uint32_t packed = 0;
        for (int i = 0; i < 4; ++i)
            packed |= static_cast<std::uint32_t>(faces[static_cast<std::size_t>(first + i)]) << (8 * i);
        return packed;
    };
    for (const Box& box : shapeBoxes(shown, BoxKind::Visual)) {
        const glm::vec3 low(box.x0, box.y0, box.z0);
        const glm::vec3 high(box.x1, box.y1, box.z1);
        Engine::Render::AvatarInstance instance;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = centre + turn * ((low / 16.0f - 0.5f) * kSize);
        instance.scale = kSize / 16.0f;
        instance.size = high - low;
        instance.base = low / 16.0f;
        instance.skyLight = light.sky;
        instance.blockLight = light.block;
        instance.tilesLow = tiles(0);
        instance.tilesHigh = tiles(4);
        out.push_back(instance);
    }
}
}

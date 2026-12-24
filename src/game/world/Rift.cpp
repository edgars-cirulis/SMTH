#include "Rift.hpp"

#include "engine/voxel/BlockTiles.hpp"
#include "game/items/ItemModels.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <numbers>

namespace Game {
namespace {
constexpr float kTurn = 2.0f * std::numbers::pi_v<float>;
constexpr int kShards = 22;
constexpr int kStones = 9;
constexpr int kBeams = 10;

float hashed(int i, int salt)
{
    const float value = std::sin(static_cast<float>(i) * 127.1f + static_cast<float>(salt) * 311.7f) * 43758.5453f;
    return value - std::floor(value);
}
}

void Rift::append(std::vector<Engine::Render::AvatarInstance>& out, const glm::dvec3& origin, float seconds) const
{
    using Engine::Voxel::BlockTile;
    if (!open())
        return;
    const float grow = std::min(age / 1.6f, 1.0f);
    const float size = stage == Stage::Collapsing ? std::max(0.0f, pause / 1.4f) : grow * grow * (3.0f - 2.0f * grow);
    if (size <= 0.01f)
        return;
    const glm::vec3 middle = glm::vec3(place - origin) + glm::vec3(0.0f, 2.4f, 0.0f);
    const glm::quat facing = glm::angleAxis(seconds * 0.22f, glm::vec3(0, 1, 0));
    const float fury = stage == Stage::Fighting ? 1.7f : 1.0f;
    ItemModel model;
    const auto box = [&model](const glm::vec3& centre, const glm::vec3& extent, const glm::quat& turn, BlockTile tile, std::uint32_t tint) {
        ModelPart part{ .centre = 16.0f * centre, .size = 16.0f * extent, .turn = turn, .tint = tint };
        part.tiles.fill(tile);
        model.parts.push_back(part);
    };
    for (int i = 0; i < kShards; ++i) {
        const float angle = kTurn * static_cast<float>(i) / static_cast<float>(kShards);
        const float beat = 0.5f + 0.5f * std::sin(seconds * (2.2f + 2.0f * hashed(i, 1)) * fury + 9.0f * hashed(i, 2));
        const float wide = (0.95f + 0.16f * beat) * size;
        const glm::vec3 at(wide * std::cos(angle), 2.05f * size * std::sin(angle) * (0.96f + 0.08f * beat), 0.10f * (beat - 0.5f));
        const glm::quat lean = facing * glm::angleAxis(angle + 0.5f * (hashed(i, 3) - 0.5f), glm::vec3(0, 0, 1));
        box(facing * at, glm::vec3(0.10f + 0.10f * hashed(i, 4), 0.42f + 0.34f * beat, 0.12f) * size, lean, BlockTile::EyeCold, 0);
    }
    for (int i = 0; i < 7; ++i) {
        const float lift = (static_cast<float>(i) - 3.0f) / 3.6f;
        const float width =
            1.5f * std::sqrt(std::max(0.0f, 1.0f - lift * lift)) * (0.92f + 0.08f * std::sin(seconds * 5.0f + static_cast<float>(i)));
        box(facing * glm::vec3(0.0f, 1.95f * lift * size, 0.0f), glm::vec3(width, 0.58f, 0.05f) * size, facing, BlockTile::CoalBlock,
            packTint(0x16062a, 0.85f));
    }
    for (int i = 0; i < kStones; ++i) {
        const float angle = seconds * (0.35f + 0.25f * hashed(i, 5)) * fury + kTurn * hashed(i, 6);
        const float away = (1.9f + 1.3f * hashed(i, 7)) * size;
        const glm::vec3 at(away * std::cos(angle), 1.7f * std::sin(seconds * 0.6f + 6.0f * hashed(i, 8)) * size, away * std::sin(angle));
        const float edge = (0.16f + 0.22f * hashed(i, 9)) * size;
        box(at, glm::vec3(edge), glm::angleAxis(angle * 2.0f, glm::normalize(glm::vec3(hashed(i, 10), 1.0f, hashed(i, 11)))),
            i % 3 == 0 ? BlockTile::RuneStone : BlockTile::Deepslate, 0);
    }
    for (int i = 0; i < kBeams; ++i) {
        const float climb = std::fmod(seconds * (3.0f + 2.0f * hashed(i, 12)) + 26.0f * hashed(i, 13), 26.0f);
        const float thin = 0.11f * size * (1.0f - climb / 26.0f);
        box(glm::vec3(0.0f, 2.2f + climb, 0.0f), { thin, 1.6f + 1.4f * hashed(i, 14), thin }, facing, BlockTile::EyeCold, 0);
    }
    appendItem(out, model, { middle, glm::quat(1.0f, 0.0f, 0.0f, 0.0f), 1.0f }, { 1.0f, 1.0f });
}
}

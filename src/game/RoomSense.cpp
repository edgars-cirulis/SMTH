#include "RoomSense.hpp"

#include "BlockSounds.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
using namespace Engine::Voxel;

constexpr int kRays = 64;
constexpr float kFarthest = 28.0f;
constexpr float kStep = 0.9f;
constexpr int kCoverHeight = 48;

float hardnessOf(BlockId id) noexcept
{
    using Engine::Audio::SoundMaterial;
    switch (soundMaterialOf(id)) {
        case SoundMaterial::Stone:
        case SoundMaterial::Metal:
        case SoundMaterial::Glass:
            return 1.0f;
        case SoundMaterial::Wood:
            return 0.60f;
        case SoundMaterial::Soil:
        case SoundMaterial::Gravel:
        case SoundMaterial::Sand:
            return 0.45f;
        default:
            return 0.15f;
    }
}

bool blocksSound(BlockId id) noexcept
{
    const BlockDefinition& block = blockDefinition(id);
    return block.solid && !block.isShaped();
}
}

float Room::weatherThroughRoof() const noexcept
{
    return std::exp(-std::max(cover - 1.0f, 0.0f) / 3.0f);
}

float Room::echo() const noexcept
{
    return 0.55f * enclosure * enclosure * std::sqrt(hardness);
}

float Room::echoSeconds() const noexcept
{
    return std::clamp((0.18f + 0.13f * size) * (0.35f + 0.65f * hardness), 0.18f, 2.8f);
}

Room senseRoom(BlockView& blocks, const glm::dvec3& ears)
{
    const auto at = [&blocks](const glm::dvec3& p) {
        return blocks.get(static_cast<int>(std::floor(p.x)), static_cast<int>(std::floor(p.y)), static_cast<int>(std::floor(p.z)));
    };
    const float golden = std::numbers::pi_v<float> * (3.0f - std::sqrt(5.0f));
    float hits = 0.0f;
    float distances = 0.0f;
    float hardness = 0.0f;
    float upward = 0.0f;
    float open = 0.0f;
    for (int ray = 0; ray < kRays; ++ray) {
        const float height = 1.0f - 2.0f * (static_cast<float>(ray) + 0.5f) / static_cast<float>(kRays);
        const float ring = std::sqrt(1.0f - height * height);
        const float turn = golden * static_cast<float>(ray);
        const glm::dvec3 direction(ring * std::cos(turn), height, ring * std::sin(turn));
        float distance = kStep;
        BlockId hit = Air;
        for (; distance < kFarthest; distance += kStep) {
            const BlockId id = at(ears + direction * static_cast<double>(distance));
            if (blocksSound(id)) {
                hit = id;
                break;
            }
        }
        if (hit != Air) {
            hits += 1.0f;
            hardness += hardnessOf(hit);
            distances += distance;
        }
        const float weight = std::max(height + 0.15f, 0.0f);
        upward += weight;
        open += hit == Air ? weight : 0.0f;
    }

    Room room;
    room.enclosure = hits / static_cast<float>(kRays);
    room.size = hits > 0.0f ? distances / hits : kFarthest;
    room.hardness = hits > 0.0f ? hardness / hits : 0.0f;
    room.openSky = open / upward;
    for (int rise = 1; rise <= kCoverHeight; ++rise)
        room.cover += blocksSound(at(ears + glm::dvec3(0.0, rise, 0.0))) ? 1.0f : 0.0f;
    return room;
}

Room blend(const Room& from, const Room& to, float amount)
{
    return { std::lerp(from.enclosure, to.enclosure, amount), std::lerp(from.size, to.size, amount),
             std::lerp(from.hardness, to.hardness, amount), std::lerp(from.openSky, to.openSky, amount),
             std::lerp(from.cover, to.cover, amount) };
}
}

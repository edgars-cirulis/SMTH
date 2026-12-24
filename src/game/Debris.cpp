#include "Debris.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
constexpr float kGravity = 16.0f;
constexpr float kBounce = 0.28f;
constexpr float kSlide = 6.0f;
constexpr float kShrinkSeconds = 0.25f;
constexpr float kCellsPerBlock = 16.0f;

int cellOf(double value)
{
    return static_cast<int>(std::floor(value));
}
}

float Debris::random()
{
    state ^= state << 13u;
    state ^= state >> 17u;
    state ^= state << 5u;
    return static_cast<float>(state & 0xffffffu) / 16777216.0f;
}

void Debris::burst(Engine::Voxel::Int3 cell, Engine::Voxel::BlockId id, const Engine::Voxel::BoxList& boxes, BlockLight light)
{
    const Engine::Voxel::BlockDefinition& block = Engine::Voxel::blockDefinition(id);
    if (id == Engine::Voxel::Air || Engine::Voxel::isWater(id) || block.plant || boxes.empty())
        return;
    if (pieces.size() + kPiecesPerBlock > kMaxPieces)
        pieces.erase(pieces.begin(), pieces.begin() + static_cast<std::ptrdiff_t>(pieces.size() + kPiecesPerBlock - kMaxPieces));

    const glm::dvec3 corner(cell.x, cell.y, cell.z);
    for (std::size_t i = 0; i < kPiecesPerBlock; ++i) {
        const Engine::Voxel::Box& box = *(boxes.begin() + static_cast<std::ptrdiff_t>(i % static_cast<std::size_t>(boxes.count)));
        const glm::vec3 low(box.x0, box.y0, box.z0);
        const glm::vec3 high(box.x1, box.y1, box.z1);
        const glm::vec3 inside = glm::mix(low, high, glm::vec3(random(), random(), random()) * 0.8f + 0.1f) / kCellsPerBlock;
        Piece piece;
        piece.position = corner + glm::dvec3(inside);
        piece.velocity = (inside - 0.5f) * 3.6f + glm::vec3(random() - 0.5f, 1.4f + 1.6f * random(), random() - 0.5f);
        piece.spinAxis = glm::normalize(glm::vec3(random() - 0.5f, random() - 0.5f, random() - 0.5f) + glm::vec3(0.01f));
        piece.texture = glm::floor(inside * kCellsPerBlock) / kCellsPerBlock;
        piece.angle = 6.2831853f * random();
        piece.spin = 12.0f * (random() - 0.5f);
        piece.size = 1.0f + 1.6f * random();
        piece.lifetime = 0.55f + 0.6f * random();
        piece.tile = static_cast<std::uint32_t>(i % 3 == 0 ? block.top : block.side);
        piece.light = light;
        pieces.push_back(piece);
    }
}

void Debris::update(float seconds, const SolidQuery& isSolid)
{
    for (Piece& piece : pieces) {
        piece.age += seconds;
        piece.velocity.y -= kGravity * seconds;
        bool resting = false;
        for (int axis = 0; axis < 3; ++axis) {
            glm::dvec3 next = piece.position;
            next[axis] += static_cast<double>(piece.velocity[axis] * seconds);
            if (isSolid(cellOf(next.x), cellOf(next.y), cellOf(next.z))) {
                resting |= axis == 1;
                piece.velocity[axis] *= -kBounce;
            } else {
                piece.position = next;
            }
        }
        if (resting) {
            const float keep = std::exp(-kSlide * seconds);
            piece.velocity.x *= keep;
            piece.velocity.z *= keep;
            piece.spin *= keep;
        }
        piece.angle += piece.spin * seconds;
    }
    std::erase_if(pieces, [](const Piece& piece) { return piece.age >= piece.lifetime; });
}

void Debris::append(std::vector<Engine::Render::AvatarInstance>& out, const glm::dvec3& origin) const
{
    for (const Piece& piece : pieces) {
        const float remaining = std::clamp((piece.lifetime - piece.age) / kShrinkSeconds, 0.0f, 1.0f);
        const float edge = piece.size * remaining;
        const glm::quat turn = glm::angleAxis(piece.angle, piece.spinAxis);
        const glm::vec3 half = turn * glm::vec3(0.5f * edge / kCellsPerBlock);
        Engine::Render::AvatarInstance instance;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = glm::vec3(piece.position - origin) - half;
        instance.scale = remaining / kCellsPerBlock;
        instance.size = glm::vec3(piece.size);
        instance.base = piece.texture;
        instance.skyLight = piece.light.sky;
        instance.blockLight = piece.light.block;
        instance.tilesLow = piece.tile * 0x01010101u;
        instance.tilesHigh = piece.tile * 0x01010101u;
        out.push_back(instance);
    }
}
}

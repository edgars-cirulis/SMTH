#pragma once

#include "engine/render/ShaderInterface.hpp"
#include "engine/voxel/BlockShape.hpp"
#include "engine/voxel/Blocks.hpp"

#include <cstdint>
#include <functional>
#include <glm/glm.hpp>
#include <glm/gtc/quaternion.hpp>
#include <vector>

namespace Game {
struct BlockLight {
    float sky = 1.0f;
    float block = 0.0f;
};

class Debris {
   public:
    using SolidQuery = std::function<bool(int x, int y, int z)>;

    static constexpr std::size_t kPiecesPerBlock = 26;
    static constexpr std::size_t kMaxPieces = 160;

    void burst(Engine::Voxel::Int3 cell, Engine::Voxel::BlockId id, const Engine::Voxel::BoxList& boxes, BlockLight light);
    void update(float seconds, const SolidQuery& isSolid);
    void append(std::vector<Engine::Render::AvatarInstance>& out, const glm::dvec3& origin) const;

    std::size_t count() const noexcept { return pieces.size(); }

   private:
    struct Piece {
        glm::dvec3 position{ 0.0 };
        glm::vec3 velocity{ 0.0f };
        glm::vec3 spinAxis{ 0.0f, 1.0f, 0.0f };
        glm::vec3 texture{ 0.0f };
        float angle = 0.0f;
        float spin = 0.0f;
        float size = 1.0f;
        float age = 0.0f;
        float lifetime = 1.0f;
        std::uint32_t tile = 0;
        BlockLight light;
    };

    float random();

    std::vector<Piece> pieces;
    std::uint32_t state = 0x9e3779b9u;
};
}

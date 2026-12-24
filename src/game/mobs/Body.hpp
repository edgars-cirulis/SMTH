#pragma once

#include "engine/voxel/VoxelWorld.hpp"

#include <glm/glm.hpp>

namespace Game {
struct Body {
    glm::dvec3 position{ 0.0 };
    glm::dvec3 velocity{ 0.0 };
    double halfWidth = 0.3;
    double height = 1.8;
    bool grounded = false;
    bool inWater = false;
    bool inLava = false;
    bool blocked = false;
    double fallen = 0.0;
    double landedFrom = 0.0;

    bool overlaps(const glm::dvec3& low, const glm::dvec3& high) const noexcept;
    glm::dvec3 low() const noexcept { return position - glm::dvec3(halfWidth, 0.0, halfWidth); }
    glm::dvec3 high() const noexcept { return position + glm::dvec3(halfWidth, height, halfWidth); }
};

struct BodyRules {
    double gravity = 26.0;
    double drag = 0.2;
    double groundDrag = 10.0;
    double buoyancy = 34.0;
    double stepUp = 0.0;
    double bounce = 0.0;
};

void moveBody(Body& body, double seconds, const BodyRules& rules, Engine::Voxel::BlockView& blocks);
bool bodyFits(const Body& body, const glm::dvec3& position, Engine::Voxel::BlockView& blocks);
bool seesThrough(const glm::dvec3& from, const glm::dvec3& to, Engine::Voxel::BlockView& blocks);
}

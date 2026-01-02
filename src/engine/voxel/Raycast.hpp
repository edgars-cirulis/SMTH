#pragma once

#include "VoxelTypes.hpp"

#include <array>
#include <cmath>
#include <limits>
#include <optional>

namespace Engine::Voxel {
struct RayHit {
    Int3 block;
    Int3 normal;
};

template <typename IsTarget>
std::optional<RayHit> raycast(const std::array<double, 3>& origin,
                              const std::array<double, 3>& direction,
                              double maxDistance,
                              IsTarget&& isTarget)
{
    constexpr double never = std::numeric_limits<double>::infinity();
    std::array<int, 3> cell{};
    std::array<int, 3> step{};
    std::array<double, 3> next{};
    std::array<double, 3> width{};

    for (std::size_t axis = 0; axis < 3; ++axis) {
        cell[axis] = static_cast<int>(std::floor(origin[axis]));
        step[axis] = direction[axis] > 0.0 ? 1 : (direction[axis] < 0.0 ? -1 : 0);
        width[axis] = step[axis] != 0 ? std::abs(1.0 / direction[axis]) : never;
        const double inside = origin[axis] - cell[axis];
        next[axis] = step[axis] != 0 ? (step[axis] > 0 ? 1.0 - inside : inside) * width[axis] : never;
    }

    std::array<int, 3> normal{};
    for (;;) {
        if (isTarget(cell[0], cell[1], cell[2]))
            return RayHit{ { cell[0], cell[1], cell[2] }, { normal[0], normal[1], normal[2] } };

        const std::size_t axis = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        if (next[axis] > maxDistance)
            return std::nullopt;
        cell[axis] += step[axis];
        next[axis] += width[axis];
        normal = {};
        normal[axis] = -step[axis];
    }
}
}

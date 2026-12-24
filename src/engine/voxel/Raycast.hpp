#pragma once

#include "BlockShape.hpp"
#include "VoxelTypes.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <optional>
#include <utility>

namespace Engine::Voxel {
struct RayHit {
    Int3 block;
    Int3 normal;
    std::array<double, 3> point{};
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
            return RayHit{ { cell[0], cell[1], cell[2] }, { normal[0], normal[1], normal[2] }, origin };

        const std::size_t axis = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        if (next[axis] > maxDistance)
            return std::nullopt;
        cell[axis] += step[axis];
        next[axis] += width[axis];
        normal = {};
        normal[axis] = -step[axis];
    }
}

struct BoxEntry {
    double distance = 0.0;
    int axis = -1;
    int sign = 0;
};

inline std::optional<BoxEntry> enterBox(const std::array<double, 3>& origin,
                                        const std::array<double, 3>& direction,
                                        const std::array<double, 3>& low,
                                        const std::array<double, 3>& high)
{
    double near = -std::numeric_limits<double>::infinity();
    double far = std::numeric_limits<double>::infinity();
    int axisOfNear = -1;
    for (int axis = 0; axis < 3; ++axis) {
        const auto a = static_cast<std::size_t>(axis);
        if (direction[a] == 0.0) {
            if (origin[a] < low[a] || origin[a] > high[a])
                return std::nullopt;
            continue;
        }
        double t0 = (low[a] - origin[a]) / direction[a];
        double t1 = (high[a] - origin[a]) / direction[a];
        if (t0 > t1)
            std::swap(t0, t1);
        if (t0 > near) {
            near = t0;
            axisOfNear = axis;
        }
        far = std::min(far, t1);
        if (near > far)
            return std::nullopt;
    }
    if (far < 0.0)
        return std::nullopt;
    if (near < 0.0)
        return BoxEntry{ 0.0, -1, 0 };
    return BoxEntry{ near, axisOfNear, direction[static_cast<std::size_t>(axisOfNear)] > 0.0 ? -1 : 1 };
}

template <typename BoxesAt>
std::optional<RayHit> raycastBoxes(const std::array<double, 3>& origin,
                                   const std::array<double, 3>& direction,
                                   double maxDistance,
                                   BoxesAt&& boxesAt)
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

    for (;;) {
        const BoxList boxes = boxesAt(cell[0], cell[1], cell[2]);
        std::optional<BoxEntry> best;
        for (const Box& box : boxes) {
            const std::array<double, 3> low{ cell[0] + box.x0 / 16.0, cell[1] + box.y0 / 16.0, cell[2] + box.z0 / 16.0 };
            const std::array<double, 3> high{ cell[0] + box.x1 / 16.0, cell[1] + box.y1 / 16.0, cell[2] + box.z1 / 16.0 };
            if (const std::optional<BoxEntry> entry = enterBox(origin, direction, low, high);
                entry && entry->distance <= maxDistance && (!best || entry->distance < best->distance))
                best = entry;
        }
        if (best) {
            RayHit hit;
            hit.block = { cell[0], cell[1], cell[2] };
            if (best->axis >= 0) {
                std::array<int, 3> normal{};
                normal[static_cast<std::size_t>(best->axis)] = best->sign;
                hit.normal = { normal[0], normal[1], normal[2] };
            }
            for (std::size_t axis = 0; axis < 3; ++axis)
                hit.point[axis] = origin[axis] + direction[axis] * best->distance;
            return hit;
        }
        const std::size_t axis = next[0] < next[1] ? (next[0] < next[2] ? 0 : 2) : (next[1] < next[2] ? 1 : 2);
        if (next[axis] > maxDistance)
            return std::nullopt;
        cell[axis] += step[axis];
        next[axis] += width[axis];
    }
}
}

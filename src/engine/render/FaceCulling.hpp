#pragma once

#include "ShadowCascades.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>

namespace Engine::Render {
inline std::uint8_t groupsFacing(const Aabb& box, const glm::vec3& eye)
{
    constexpr float kMargin = 0.05f;
    std::uint8_t groups = (1u << Voxel::kCutoutGroup) | (1u << Voxel::kPlantGroup);
    for (int axis = 0; axis < 3; ++axis) {
        if (eye[axis] > box.min[axis] - kMargin)
            groups |= 1u << Voxel::faceOf(axis, 1);
        if (eye[axis] < box.max[axis] + kMargin)
            groups |= 1u << Voxel::faceOf(axis, -1);
    }
    return groups;
}

inline std::uint8_t groupsLitBy(const glm::vec3& towardsLight)
{
    constexpr float kEdgeOn = 1.0e-4f;
    std::uint8_t groups = 1u << Voxel::kCutoutGroup;
    for (int axis = 0; axis < 3; ++axis) {
        if (towardsLight[axis] > kEdgeOn)
            groups |= 1u << Voxel::faceOf(axis, 1);
        if (towardsLight[axis] < -kEdgeOn)
            groups |= 1u << Voxel::faceOf(axis, -1);
    }
    return groups;
}

struct IndexRange {
    std::uint32_t first;
    std::uint32_t count;
};
inline constexpr std::size_t kMaxIndexRanges = (Voxel::kFaceGroups + 1) / 2;

inline std::size_t solidRanges(std::uint32_t firstIndex,
                               const std::array<std::uint32_t, Voxel::kFaceGroups + 1>& groupStart,
                               std::uint8_t groups,
                               std::array<IndexRange, kMaxIndexRanges>& out)
{
    std::size_t count = 0;
    std::uint32_t end = 0;
    for (int group = 0; group < Voxel::kFaceGroups; ++group) {
        const std::uint32_t from = groupStart[static_cast<std::size_t>(group)];
        const std::uint32_t to = groupStart[static_cast<std::size_t>(group) + 1];
        if (from == to || (groups & (1u << group)) == 0)
            continue;
        if (count > 0 && from == end) {
            out[count - 1].count += to - from;
        } else {
            out[count++] = { firstIndex + from, to - from };
        }
        end = to;
    }
    return count;
}
}

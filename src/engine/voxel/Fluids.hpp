#pragma once

#include "Blocks.hpp"

#include <array>
#include <cmath>

namespace Engine::Voxel {
inline constexpr int kFullWaterHeight = 16;

constexpr int waterOwnHeight(int amount) noexcept
{
    constexpr std::array<int, 9> heights{ 0, 2, 4, 5, 7, 9, 11, 12, 14 };
    return heights[static_cast<std::size_t>(amount < 0 ? 0 : (amount > 8 ? 8 : amount))];
}

template <typename BlockAt>
int waterCellHeight(const BlockAt& blockAt, int x, int y, int z)
{
    const BlockId id = blockAt(x, y, z);
    if (isWater(id))
        return isWater(blockAt(x, y + 1, z)) ? kFullWaterHeight : waterOwnHeight(waterAmount(id));
    return blockDefinition(id).solid ? -1 : 0;
}

template <typename BlockAt>
int waterCornerHeight(const BlockAt& blockAt, int x, int y, int z, int dx, int dz)
{
    const int own = waterCellHeight(blockAt, x, y, z);
    if (own >= kFullWaterHeight)
        return kFullWaterHeight;
    const int alongX = waterCellHeight(blockAt, x + dx, y, z);
    const int alongZ = waterCellHeight(blockAt, x, y, z + dz);
    if (alongX >= kFullWaterHeight || alongZ >= kFullWaterHeight)
        return kFullWaterHeight;

    int sum = 0;
    int weight = 0;
    const auto add = [&](int height) {
        if (height >= 13) {
            sum += height * 10;
            weight += 10;
        } else if (height >= 0) {
            sum += height;
            weight += 1;
        }
    };
    if (alongX > 0 || alongZ > 0) {
        const int diagonal = waterCellHeight(blockAt, x + dx, y, z + dz);
        if (diagonal >= kFullWaterHeight)
            return kFullWaterHeight;
        add(diagonal);
    }
    add(own);
    add(alongZ);
    add(alongX);
    return weight > 0 ? (sum + weight / 2) / weight : own;
}

template <typename BlockAt>
double waterHeight(const BlockAt& blockAt, int x, int y, int z)
{
    const BlockId id = blockAt(x, y, z);
    if (!isWater(id))
        return 0.0;
    return isWater(blockAt(x, y + 1, z)) ? 1.0 : static_cast<double>(waterAmount(id)) / 9.0;
}

struct WaterFlow {
    double x = 0.0;
    double y = 0.0;
    double z = 0.0;
};

template <typename BlockAt>
WaterFlow waterFlow(const BlockAt& blockAt, int x, int y, int z)
{
    const BlockId id = blockAt(x, y, z);
    if (!isWater(id))
        return {};
    const double own = static_cast<double>(waterAmount(id)) / 9.0;
    constexpr std::array<std::array<int, 2>, 4> directions{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };

    WaterFlow flow;
    for (const auto& [dx, dz] : directions) {
        const BlockId beside = blockAt(x + dx, y, z + dz);
        if (!isWater(beside) && blockDefinition(beside).solid)
            continue;
        double height = isWater(beside) ? static_cast<double>(waterAmount(beside)) / 9.0 : 0.0;
        double difference = 0.0;
        if (height == 0.0) {
            const BlockId lower = blockAt(x + dx, y - 1, z + dz);
            if (isWater(lower)) {
                height = static_cast<double>(waterAmount(lower)) / 9.0;
                difference = own - (height - 8.0 / 9.0);
            }
        } else {
            difference = own - height;
        }
        flow.x += dx * difference;
        flow.z += dz * difference;
    }
    if (id == Blocks::FallingWater) {
        for (const auto& [dx, dz] : directions) {
            const auto stopsWater = [&](int yy) {
                const BlockId block = blockAt(x + dx, yy, z + dz);
                return !isWater(block) && blockDefinition(block).solid;
            };
            if (stopsWater(y) || stopsWater(y + 1)) {
                const double length = std::sqrt(flow.x * flow.x + flow.z * flow.z);
                if (length > 0.0) {
                    flow.x /= length;
                    flow.z /= length;
                }
                flow.y -= 6.0;
                break;
            }
        }
    }
    const double length = std::sqrt(flow.x * flow.x + flow.y * flow.y + flow.z * flow.z);
    if (length > 0.0) {
        flow.x /= length;
        flow.y /= length;
        flow.z /= length;
    }
    return flow;
}
}

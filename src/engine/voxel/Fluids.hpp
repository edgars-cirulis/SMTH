#pragma once

#include "Blocks.hpp"

#include <array>
#include <cmath>

namespace Engine::Voxel {

// How water stands in a block and how it pushes. Everything here takes a function that gives the block
// at a position, so that the mesher (which reads a snapshot), the player and the tests (which read the
// world) share one set of rules.

// Heights are in sixteenths of a block, because that is what a vertex can hold (see PackedVertex.hpp).
inline constexpr int kFullWaterHeight = 16;

// How high water of that amount (see waterAmount) stands in a block with no water above it: about
// amount / 9 of the block, so that a source stands a little below the top.
constexpr int waterOwnHeight(int amount) noexcept
{
    constexpr std::array<int, 9> heights{ 0, 2, 4, 5, 7, 9, 11, 12, 14 };
    return heights[static_cast<std::size_t>(amount < 0 ? 0 : (amount > 8 ? 8 : amount))];
}

// The height of the water in the cell at (x, y, z): the whole block if there is water above it too, how
// high the amount reaches otherwise, 0 where there is no water but the water could be there (air) and -1 in
// a block that stops water.
template <typename BlockAt>
int waterCellHeight(const BlockAt& blockAt, int x, int y, int z)
{
    const BlockId id = blockAt(x, y, z);
    if (isWater(id))
        return isWater(blockAt(x, y + 1, z)) ? kFullWaterHeight : waterOwnHeight(waterAmount(id));
    return blockDefinition(id).solid ? -1 : 0;
}

// The height of the water surface at the corner of the cell (x, y, z) that lies towards (x + dx, z + dz),
// dx and dz being -1 or 1. It is the average of the cells that meet at the corner, those with a lot of
// water counting ten times as much, so that the surface slopes smoothly from one cell to the next. Like
// the game does it: water with water above, or beside it with water above that, makes the corner full.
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
        if (height >= 13) {  // 0.8 of a block.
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

// The height of the water in a cell in blocks, for bodies: 0 if there is none, 1 if there is water above
// it, otherwise amount / 9.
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

// The way the water in the cell at (x, y, z) runs, as a vector of length 1 or 0 if it stands still. It
// points from the higher water to the lower, and water that falls is pulled down.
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
            // Over an edge: water flows towards the cell beside it if there is water lower down.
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

}  // namespace Engine::Voxel

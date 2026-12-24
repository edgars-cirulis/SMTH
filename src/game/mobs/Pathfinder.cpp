#include "Pathfinder.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdlib>
#include <queue>
#include <unordered_map>

namespace Game {
namespace {
using Engine::Voxel::BlockId;
using Engine::Voxel::BlockView;
using Engine::Voxel::BoxKind;
using Engine::Voxel::Int3;
using Engine::Voxel::Int3Hash;

bool open(Int3 cell, BlockView& blocks)
{
    const BlockId id = blocks.get(cell.x, cell.y, cell.z);
    if (id == Engine::Voxel::Air)
        return true;
    if (id == Engine::Voxel::Blocks::Lava || id == Engine::Voxel::Blocks::Cactus)
        return false;
    for (const Engine::Voxel::Box& box : blocks.boxes(cell.x, cell.y, cell.z, BoxKind::Collision))
        if (box.y1 > 3)
            return false;
    return true;
}

bool floorAt(Int3 cell, BlockView& blocks)
{
    const BlockId id = blocks.get(cell.x, cell.y, cell.z);
    if (id == Engine::Voxel::Blocks::Cactus || id == Engine::Voxel::Blocks::Lava)
        return false;
    int highest = 0;
    for (const Engine::Voxel::Box& box : blocks.boxes(cell.x, cell.y, cell.z, BoxKind::Collision))
        highest = std::max<int>(highest, box.y1);
    return highest >= 8 && highest <= 16;
}

struct Step {
    float total = 0.0f;
    Int3 cell;
    bool operator<(const Step& other) const noexcept { return total > other.total; }
};

struct Visit {
    Int3 parent;
    float cost = 0.0f;
    bool closed = false;
};

float estimate(Int3 a, Int3 b)
{
    const float dx = static_cast<float>(std::abs(a.x - b.x));
    const float dz = static_cast<float>(std::abs(a.z - b.z));
    return std::max(dx, dz) + 0.41f * std::min(dx, dz) + static_cast<float>(std::abs(a.y - b.y));
}
}

bool standable(Int3 cell, int height, BlockView& blocks)
{
    for (int i = 0; i < height; ++i)
        if (!open({ cell.x, cell.y + i, cell.z }, blocks))
            return false;
    return floorAt({ cell.x, cell.y - 1, cell.z }, blocks) || Engine::Voxel::isWater(blocks.get(cell.x, cell.y, cell.z));
}

std::vector<Int3> findPath(Int3 from, Int3 to, const PathNeeds& needs, BlockView& blocks)
{
    std::unordered_map<Int3, Visit, Int3Hash> visits;
    std::priority_queue<Step> front;
    visits[from] = { from, 0.0f, false };
    front.push({ estimate(from, to), from });
    Int3 best = from;
    float bestLeft = estimate(from, to);
    int effort = needs.effort;
    while (!front.empty() && effort-- > 0) {
        const Int3 cell = front.top().cell;
        front.pop();
        Visit& here = visits[cell];
        if (here.closed)
            continue;
        here.closed = true;
        const float left = estimate(cell, to);
        if (left < bestLeft) {
            bestLeft = left;
            best = cell;
        }
        if (left < 1.5f)
            break;
        const float cost = here.cost;
        const bool headroom = open({ cell.x, cell.y + needs.height, cell.z }, blocks);
        for (int dz = -1; dz <= 1; ++dz) {
            for (int dx = -1; dx <= 1; ++dx) {
                if (dx == 0 && dz == 0)
                    continue;
                if (std::abs(cell.x + dx - from.x) > needs.range || std::abs(cell.z + dz - from.z) > needs.range)
                    continue;
                const bool diagonal = dx != 0 && dz != 0;
                if (diagonal && (!standable({ cell.x + dx, cell.y, cell.z }, needs.height, blocks) ||
                                 !standable({ cell.x, cell.y, cell.z + dz }, needs.height, blocks)))
                    continue;
                for (int dy = !diagonal && headroom ? 1 : 0; dy >= (diagonal ? 0 : -needs.drop); --dy) {
                    const Int3 next{ cell.x + dx, cell.y + dy, cell.z + dz };
                    if (dy <= 0 && !open({ next.x, cell.y, next.z }, blocks))
                        break;
                    if (!standable(next, needs.height, blocks)) {
                        if (dy < 0 && !open(next, blocks))
                            break;
                        continue;
                    }
                    const bool wet = Engine::Voxel::isWater(blocks.get(next.x, next.y, next.z));
                    const float price = cost + (diagonal ? 1.41f : 1.0f) + 0.4f * static_cast<float>(std::abs(dy)) + (wet ? 3.0f : 0.0f);
                    const auto [found, fresh] = visits.try_emplace(next, Visit{ cell, price, false });
                    if (!fresh) {
                        if (found->second.closed || found->second.cost <= price)
                            break;
                        found->second = { cell, price, false };
                    }
                    front.push({ price + estimate(next, to), next });
                    break;
                }
            }
        }
    }
    std::vector<Int3> path;
    for (Int3 cell = best; cell != from; cell = visits[cell].parent)
        path.push_back(cell);
    std::reverse(path.begin(), path.end());
    return path;
}
}

#include "FluidSimulation.hpp"

#include "Blocks.hpp"

#include <algorithm>
#include <array>
#include <utility>

namespace Engine::Voxel {
namespace {

struct Direction {
    int x;
    int z;
};
constexpr std::array<Direction, 4> kSides{ { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } } };

constexpr int kNoWay = 1000;  // A slope distance for "no drop".

// What a block does to water, and how the world is read: a column that is not loaded is stone.
class Cells {
   public:
    explicit Cells(ChunkManager& world) : world(world) {}

    BlockId at(int x, int y, int z) const
    {
        if (y < WorldMinY)
            return Blocks::Stone;
        if (y > WorldMaxY)
            return Air;
        return world.getBlockOr(x, y, z, Blocks::Stone);
    }

    // Water cannot enter it: any block but air and water.
    static bool stopsWater(BlockId id) { return id != Air && !isWater(id); }
    // Water can run through it, and could still take more: air and water that is not a source.
    static bool open(BlockId id) { return id == Air || (isWater(id) && !isWaterSource(id)); }
    // Water that reaches this cell would fall from it: there is air or water under it.
    bool hasDropBelow(int x, int y, int z) const
    {
        const BlockId below = at(x, y - 1, z);
        return below == Air || isWater(below);
    }

    bool set(int x, int y, int z, BlockId id) const { return world.setBlock(x, y, z, id, ChunkManager::LightUpdate::Later); }

    // The columns the water at (x, z) reaches all exist: otherwise what it finds there is made up.
    bool surroundingsLoaded(int x, int z) const
    {
        const int cx = floorDiv(x, ChunkSize);
        const int cz = floorDiv(z, ChunkSize);
        if (!world.isColumnLoaded(cx, cz))
            return false;
        const int localX = x - cx * ChunkSize;
        const int localZ = z - cz * ChunkSize;
        // Only a block at the edge of its column has a neighbour in another one, and the slope search
        // goes four blocks out.
        if (localX >= kSlope && localX < ChunkSize - kSlope && localZ >= kSlope && localZ < ChunkSize - kSlope)
            return true;
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx)
                if (!world.isColumnLoaded(cx + dx, cz + dz))
                    return false;
        return true;
    }

   private:
    static constexpr int kSlope = FluidSimulation::kSlopeDistance + 1;
    ChunkManager& world;
};

// The distance in blocks to the nearest place the water can fall to, going away from `fromSide` (an
// index into kSides, or -1), at most kSlopeDistance blocks.
int slopeDistance(const Cells& cells, int x, int y, int z, int depth, int cameFrom)
{
    int best = kNoWay;
    for (int side = 0; side < 4; ++side) {
        if (side == cameFrom)
            continue;
        const int nx = x + kSides[static_cast<std::size_t>(side)].x;
        const int nz = z + kSides[static_cast<std::size_t>(side)].z;
        if (!Cells::open(cells.at(nx, y, nz)))
            continue;
        if (cells.hasDropBelow(nx, y, nz))
            return depth;
        if (depth < FluidSimulation::kSlopeDistance)
            best = std::min(best, slopeDistance(cells, nx, y, nz, depth + 1, side ^ 1));
    }
    return best;
}

// What the water in a block that is not a source settles into, from what is around it: how much its
// neighbours feed it, whether water falls on it, or whether it has become a source.
BlockId settle(const Cells& cells, int x, int y, int z)
{
    int highest = 0;
    int sources = 0;
    for (const Direction& side : kSides) {
        const BlockId beside = cells.at(x + side.x, y, z + side.z);
        if (!isWater(beside))
            continue;
        highest = std::max(highest, waterAmount(beside));
        if (isWaterSource(beside))
            ++sources;
    }
    if (sources >= 2) {
        const BlockId below = cells.at(x, y - 1, z);
        if (Cells::stopsWater(below) || isWaterSource(below))
            return Blocks::Water;
    }
    if (isWater(cells.at(x, y + 1, z)))
        return Blocks::FallingWater;
    const int amount = highest - 1;
    return amount <= 0 ? Air : flowingWater(amount);
}

int sourcesBeside(const Cells& cells, int x, int y, int z)
{
    int sources = 0;
    for (const Direction& side : kSides)
        if (isWaterSource(cells.at(x + side.x, y, z + side.z)))
            ++sources;
    return sources;
}

}  // namespace

void FluidSimulation::notify(Int3 position)
{
    enqueue(position);
    enqueue({ position.x + 1, position.y, position.z });
    enqueue({ position.x - 1, position.y, position.z });
    enqueue({ position.x, position.y + 1, position.z });
    enqueue({ position.x, position.y - 1, position.z });
    enqueue({ position.x, position.y, position.z + 1 });
    enqueue({ position.x, position.y, position.z - 1 });
}

void FluidSimulation::enqueue(Int3 position)
{
    if (position.y < WorldMinY || position.y > WorldMaxY)
        return;
    if (queued.insert(position).second)
        queue.push_back(position);
}

std::size_t FluidSimulation::step(ChunkManager& world)
{
    // Water that waited for the world to load around it gets another look.
    if (!waiting.empty() && ++ticksSinceRetry >= kTicksPerFlow * kRetryMoves) {
        ticksSinceRetry = 0;
        std::vector<Int3> again;
        again.swap(waiting);
        isWaiting.clear();
        for (const Int3& position : again)
            enqueue(position);
    }
    if (queue.empty()) {
        ticksSinceFlow = 0;
        return 0;
    }
    if (++ticksSinceFlow < kTicksPerFlow)
        return 0;
    ticksSinceFlow = 0;

    // What is looked at now leaves the queue; what the looking changes goes into it for the next move.
    const std::size_t count = std::min(queue.size(), kCellsPerFlow);
    std::vector<Int3> batch(queue.begin(), queue.begin() + static_cast<std::ptrdiff_t>(count));
    for (std::size_t i = 0; i < count; ++i)
        queue.pop_front();
    for (const Int3& position : batch)
        queued.erase(position);

    std::size_t changed = 0;
    for (const Int3& position : batch)
        look(world, position, changed);
    // The light of everything that changed is worked out together.
    world.updateLight();
    return changed;
}

void FluidSimulation::look(ChunkManager& world, Int3 position, std::size_t& changed)
{
    const Cells cells(world);
    const int x = position.x;
    const int y = position.y;
    const int z = position.z;
    BlockId id = cells.at(x, y, z);
    if (!isWater(id))
        return;
    if (!cells.surroundingsLoaded(x, z)) {
        if (isWaiting.insert(position).second)
            waiting.push_back(position);
        return;
    }

    const auto place = [&](int px, int py, int pz, BlockId block) {
        if (!cells.set(px, py, pz, block))
            return false;
        ++changed;
        notify({ px, py, pz });
        return true;
    };

    // Water that is not a source takes the level its neighbours give it, or dries up.
    if (!isWaterSource(id)) {
        const BlockId settled = settle(cells, x, y, z);
        if (settled != id) {
            if (!place(x, y, z, settled))
                return;
            id = settled;
            if (!isWater(id))
                return;
        }
    }

    // Down first: air under the water fills with falling water, and only that.
    const BlockId below = cells.at(x, y - 1, z);
    bool spreadSideways = false;
    if (below == Air) {
        place(x, y - 1, z, Blocks::FallingWater);
        // A source with several sources beside it feeds the sides as well.
        spreadSideways = sourcesBeside(cells, x, y, z) >= 3;
    } else {
        // Water on water does not spread (the water below carries it); on the floor, or from a source, it does.
        spreadSideways = isWaterSource(id) || !isWater(below);
    }
    if (!spreadSideways)
        return;

    const int amount = id == Blocks::FallingWater ? 7 : waterAmount(id) - 1;
    if (amount <= 0)
        return;

    // The sides the water can go to, and how far each is from a drop. Only the nearest are used.
    std::array<int, 4> distance{};
    int nearest = kNoWay + 1;
    for (int side = 0; side < 4; ++side) {
        const int nx = x + kSides[static_cast<std::size_t>(side)].x;
        const int nz = z + kSides[static_cast<std::size_t>(side)].z;
        distance[static_cast<std::size_t>(side)] = kNoWay + 1;  // Not a way.
        if (!Cells::open(cells.at(nx, y, nz)))
            continue;
        const int far = cells.hasDropBelow(nx, y, nz) ? 0 : slopeDistance(cells, nx, y, nz, 1, side ^ 1);
        distance[static_cast<std::size_t>(side)] = far;
        nearest = std::min(nearest, far);
    }
    for (int side = 0; side < 4; ++side) {
        if (distance[static_cast<std::size_t>(side)] != nearest)
            continue;
        const int nx = x + kSides[static_cast<std::size_t>(side)].x;
        const int nz = z + kSides[static_cast<std::size_t>(side)].z;
        if (cells.at(nx, y, nz) == Air)
            place(nx, y, nz, flowingWater(amount));
    }
}

}  // namespace Engine::Voxel

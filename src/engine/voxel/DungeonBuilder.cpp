#include "DungeonBuilder.hpp"

#include "BlockShapes.hpp"

#include <algorithm>

namespace Engine::Voxel {
namespace {
constexpr BlockId kTiles = detail::idOfName("deepslate_tiles");
constexpr BlockId kBricks = detail::idOfName("stone_bricks");
constexpr BlockId kMossyBricks = detail::idOfName("mossy_stone_bricks");
constexpr BlockId kDarkBricks = detail::idOfName("deepslate_bricks");
constexpr BlockId kCarvedBricks = detail::idOfName("chiseled_stone_bricks");

constexpr std::size_t kBrickFamily = [] {
    std::size_t family = 0;
    while (detail::kFamilies[family].full != "stone_bricks")
        ++family;
    return family;
}();
constexpr auto kBrickSlab = static_cast<BlockId>(detail::kFirstSlab + kBrickFamily * detail::kSlabStates);
constexpr auto kBrickStairs = static_cast<BlockId>(detail::kFirstStairs + kBrickFamily * detail::kStairStates);
}

int DungeonBlueprint::width() const
{
    std::size_t widest = 0;
    for (const std::string_view row : layout)
        widest = std::max(widest, row.size());
    return static_cast<int>(widest);
}

DungeonBlueprint makeCryptBlueprint()
{
    return { .layout = {
                 "###############",
                 "#.....#.......#",
                 "#.....D.......#",
                 "#.....#.......#",
                 "###D#####D#####",
                 "#.......#.....#",
                 "#.......#.....#",
                 "#.......D.....#",
                 "#.......#.....#",
                 "###############",
             } };
}

DungeonBlueprint makeGrandCryptBlueprint()
{
    return { .layout = { "#####################", "#C.................C#", "#..P..P.......P..P..#", "#.........O.........#",
                         "#...................#", "#..P..P.......P..P..#", "#...................#", "#...................#",
                         "#..P..P.......P..P..#", "#...................#", "#########DDD#########", "#K..K..#.....#..K..K#",
                         "#......D.....D......#", "#......D.....D......#", "#K..K..#.....#..K..K#", "#C.....#.....#.....C#",
                         "#########DDD#########", "         ///         ", "         ///         ", "         ///         ",
                         "         ///         ", "         ///         ", "         ///         " },
             .wallHeight = 6,
             .doorHeight = 3,
             .floorBlock = kTiles,
             .wallBlock = kBricks,
             .accentBlock = kMossyBricks,
             .roofBlock = kDarkBricks,
             .pillarBlock = kCarvedBricks,
             .stepBlock = kBrickStairs };
}

namespace {
class DungeonMason {
   public:
    DungeonMason(VoxelWorld& world, const DungeonBlueprint& plan, Int3 origin) : world(world), plan(plan), origin(origin) {}

    void put(int x, int height, int z, BlockId id) { placed += world.setBlock(origin.x + x, origin.y + height, origin.z + z, id); }

    BlockId masonry(int x, int height, int z) const
    {
        const int spread = (x * 7 + z * 13 + height * 5) % 11;
        return spread < 3 ? plan.accentBlock : plan.wallBlock;
    }

    void step(int x, int height, int z)
    {
        if (world.getBlock(origin.x + x, origin.y + height, origin.z + z) == Air)
            put(x, height, z, withState(plan.stepBlock, makeStairState(North, 0)));
    }

    void cell(int x, int z, char kind)
    {
        put(x, 0, z, plan.floorBlock);
        for (int height = 1; height <= plan.wallHeight; ++height) {
            const bool walled = kind == '#' || (kind == 'D' && plan.doorHeight > 0 && height > plan.doorHeight);
            if (walled && plan.roofBlock != Air)
                put(x, height, z, masonry(x, height, z));
            else if (walled)
                put(x, height, z, height == plan.wallHeight && (x + z) % 4 == 0 ? plan.accentBlock : plan.wallBlock);
            else if (kind == 'P')
                put(x, height, z, height == 4 ? Blocks::AetherCrystalOre : plan.pillarBlock);
        }
        if (kind == 'C')
            put(x, 1, z, Blocks::Chest);
        if (kind == 'K') {
            put(x, 1, z, plan.pillarBlock);
            put(x, 2, z, kBrickSlab);
        }
        if (plan.roofBlock != Air) {
            put(x, plan.wallHeight + 1, z, plan.roofBlock);
            const bool rim = x == 0 || x == plan.width() - 1 || z == 0;
            if (rim && (x + z) % 2 == 0)
                put(x, plan.wallHeight + 2, z, plan.accentBlock);
        }
    }

    std::size_t placed = 0;

   private:
    VoxelWorld& world;
    const DungeonBlueprint& plan;
    Int3 origin;
};
}

std::size_t buildDungeon(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin)
{
    DungeonMason mason(world, blueprint, origin);
    int steps = 0;
    for (int z = 0; z < blueprint.depth(); ++z) {
        const std::string_view row = blueprint.layout[static_cast<std::size_t>(z)];
        const bool stairs = row.find('/') != std::string_view::npos;
        for (int x = 0; x < static_cast<int>(row.size()); ++x) {
            const char kind = row[static_cast<std::size_t>(x)];
            if (kind == '/')
                mason.step(x, -steps, z);
            else if (kind != ' ')
                mason.cell(x, z, kind);
        }
        steps += stairs ? 1 : 0;
    }
    return mason.placed;
}

Int3 dungeonThrone(const DungeonBlueprint& blueprint, Int3 origin)
{
    for (int z = 0; z < blueprint.depth(); ++z) {
        const std::size_t x = blueprint.layout[static_cast<std::size_t>(z)].find('O');
        if (x != std::string_view::npos)
            return { origin.x + static_cast<int>(x), origin.y + 1, origin.z + z };
    }
    return { origin.x + blueprint.width() / 2, origin.y + 1, origin.z + blueprint.depth() / 2 };
}
}

#include "DungeonBuilder.hpp"

#include <algorithm>

namespace Engine::Voxel {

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

std::size_t buildDungeon(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin)
{
    std::size_t placed = 0;
    for (int z = 0; z < blueprint.depth(); ++z) {
        const std::string_view row = blueprint.layout[static_cast<std::size_t>(z)];
        for (int x = 0; x < static_cast<int>(row.size()); ++x) {
            const char cell = row[static_cast<std::size_t>(x)];
            if (cell == ' ')
                continue;

            placed += world.setBlock(origin.x + x, origin.y, origin.z + z, blueprint.floorBlock);
            for (int height = 1; height <= blueprint.wallHeight; ++height) {
                const int y = origin.y + height;
                if (cell == '#') {
                    const bool accent = height == blueprint.wallHeight && (x + z) % 4 == 0;
                    placed += world.setBlock(origin.x + x, y, origin.z + z, accent ? blueprint.accentBlock : blueprint.wallBlock);
                } else if (cell == 'D') {
                    world.setBlock(origin.x + x, y, origin.z + z, Air);
                }
            }
        }
    }
    return placed;
}

}  // namespace Engine::Voxel

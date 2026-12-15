#include "DungeonBuilder.hpp"

#include <algorithm>

namespace Engine::Voxel {

DungeonBlueprint DungeonBuilder::makeCryptBlueprint()
{
    DungeonBlueprint blueprint;
    blueprint.name = "Mossbound Crypt";
    blueprint.wallHeight = 5;
    blueprint.layout = {
        "###############", "#.....#.......#", "#.....D.......#", "#.....#.......#", "###D#####D#####",
        "#.......#.....#", "#.......#.....#", "#.......D.....#", "#.......#.....#", "###############",
    };
    return blueprint;
}

DungeonBuildResult DungeonBuilder::build(VoxelWorld& world, const DungeonBlueprint& blueprint, Int3 origin)
{
    DungeonBuildResult result{};
    result.origin = origin;
    if (blueprint.layout.empty())
        return result;

    std::size_t width = 0;
    for (const auto& row : blueprint.layout)
        width = std::max(width, row.size());
    result.size = { static_cast<int>(width), blueprint.wallHeight + 1, static_cast<int>(blueprint.layout.size()) };

    for (std::size_t z = 0; z < blueprint.layout.size(); ++z) {
        const std::string& row = blueprint.layout[z];
        for (std::size_t x = 0; x < row.size(); ++x) {
            const char cell = row[x];
            if (cell == ' ')
                continue;
            // Every occupied blueprint cell receives a floor tile; only '#'
            // cells rise into walls and 'D' cells remain open doorways.
            if (world.setBlock(origin.x + int(x), origin.y, origin.z + int(z), blueprint.floorBlock))
                ++result.blocksPlaced;
            if (cell == '#') {
                for (int y = 1; y <= blueprint.wallHeight; ++y) {
                    const BlockId wall = (y == blueprint.wallHeight && ((x + z) % 4 == 0)) ? blueprint.accentBlock : blueprint.wallBlock;
                    if (world.setBlock(origin.x + int(x), origin.y + y, origin.z + int(z), wall))
                        ++result.blocksPlaced;
                }
            } else if (cell == 'D') {
                // Doorways remain open; their sides are framed with accent blocks.
                for (int y = 1; y <= blueprint.wallHeight; ++y) {
                    if (world.setBlock(origin.x + int(x), origin.y + y, origin.z + int(z), Air))
                        ++result.blocksPlaced;
                }
            }
        }
    }
    return result;
}

}  // namespace Engine::Voxel

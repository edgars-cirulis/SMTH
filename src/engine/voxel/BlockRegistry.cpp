#include "BlockRegistry.hpp"

#include <algorithm>
#include <utility>

namespace Engine::Voxel {

BlockRegistry::BlockRegistry()
{
    definitions.push_back(BlockDefinition{});  // ID zero is always air.
}

bool BlockRegistry::registerBlock(BlockDefinition definition, std::string* error)
{
    if (definition.id == Air) {
        if (error)
            *error = "Block ID zero is reserved for air";
        return false;
    }
    if (definition.name.empty()) {
        if (error)
            *error = "Block name cannot be empty";
        return false;
    }
    if (definition.name == "air") {
        if (error)
            *error = "Block name 'air' is reserved for ID zero";
        return false;
    }
    if (definition.id > 4095) {
        if (error)
            *error = "Block ID exceeds the supported 12-bit range";
        return false;
    }
    if (definition.id < definitions.size() && !definitions[definition.id].name.empty() && definitions[definition.id].id != Air) {
        if (error)
            *error = "Block ID is already registered";
        return false;
    }
    const auto duplicate = std::find_if(definitions.begin(), definitions.end(),
                                        [&](const BlockDefinition& item) { return item.id != Air && item.name == definition.name; });
    if (duplicate != definitions.end()) {
        if (error)
            *error = "Block name is already registered";
        return false;
    }

    if (definitions.size() <= definition.id)
        definitions.resize(static_cast<std::size_t>(definition.id) + 1);
    definitions[definition.id] = std::move(definition);
    return true;
}

const BlockDefinition& BlockRegistry::get(BlockId id) const noexcept
{
    static const BlockDefinition air{};
    if (id >= definitions.size() || definitions[id].name.empty())
        return air;
    return definitions[id];
}

BlockId BlockRegistry::find(std::string_view name) const noexcept
{
    for (const auto& definition : definitions) {
        if (definition.id != Air && definition.name == name)
            return definition.id;
    }
    return Air;
}

BlockRegistry BlockRegistry::makeDefault()
{
    BlockRegistry registry;
    const auto tile = [](BlockTextureTile value) { return static_cast<std::uint8_t>(value); };
    const auto add = [&](BlockId id, const char* name, Float4 color, BlockTextureTile top, BlockTextureTile side, BlockTextureTile bottom,
                         bool solid = true, bool occludes = true, RenderLayer layer = RenderLayer::Opaque) {
        BlockDefinition definition;
        definition.id = id;
        definition.name = name;
        definition.color = color;
        definition.renderLayer = layer;
        definition.solid = solid;
        definition.occludesFaces = occludes;
        definition.castsAmbientOcclusion = solid && occludes;
        definition.topTexture = tile(top);
        definition.sideTexture = tile(side);
        definition.bottomTexture = tile(bottom);
        registry.registerBlock(std::move(definition));
    };

    add(Grass, "grass", { 0.40f, 0.70f, 0.29f, 1.0f }, BlockTextureTile::GrassTop, BlockTextureTile::GrassSide, BlockTextureTile::Dirt);
    add(Dirt, "dirt", { 0.48f, 0.32f, 0.20f, 1.0f }, BlockTextureTile::Dirt, BlockTextureTile::Dirt, BlockTextureTile::Dirt);
    add(Stone, "stone", { 0.58f, 0.60f, 0.63f, 1.0f }, BlockTextureTile::Stone, BlockTextureTile::Stone, BlockTextureTile::DarkStone);
    add(Sand, "sand", { 0.82f, 0.73f, 0.50f, 1.0f }, BlockTextureTile::Sand, BlockTextureTile::Sand, BlockTextureTile::Sand);
    add(Wood, "wood", { 0.48f, 0.29f, 0.16f, 1.0f }, BlockTextureTile::WoodEnd, BlockTextureTile::WoodSide, BlockTextureTile::WoodEnd);
    add(Leaves, "leaves", { 0.25f, 0.55f, 0.25f, 1.0f }, BlockTextureTile::Leaves, BlockTextureTile::Leaves, BlockTextureTile::Leaves, true,
        false, RenderLayer::Cutout);
    add(Brick, "brick", { 0.64f, 0.31f, 0.23f, 1.0f }, BlockTextureTile::Brick, BlockTextureTile::Brick, BlockTextureTile::Brick);
    add(Moss, "moss", { 0.32f, 0.48f, 0.28f, 1.0f }, BlockTextureTile::Moss, BlockTextureTile::Moss, BlockTextureTile::Moss);
    add(Water, "water", { 0.24f, 0.48f, 0.78f, 0.70f }, BlockTextureTile::Water, BlockTextureTile::Water, BlockTextureTile::Water, false,
        false, RenderLayer::Transparent);
    add(Snow, "snow", { 0.86f, 0.91f, 0.96f, 1.0f }, BlockTextureTile::Snow, BlockTextureTile::Snow, BlockTextureTile::Snow);
    add(Clay, "clay", { 0.62f, 0.46f, 0.39f, 1.0f }, BlockTextureTile::Clay, BlockTextureTile::Clay, BlockTextureTile::Clay);
    add(PineLeaves, "pine_leaves", { 0.16f, 0.40f, 0.30f, 1.0f }, BlockTextureTile::PineLeaves, BlockTextureTile::PineLeaves,
        BlockTextureTile::PineLeaves, true, false, RenderLayer::Cutout);
    add(AutumnLeaves, "autumn_leaves", { 0.82f, 0.39f, 0.13f, 1.0f }, BlockTextureTile::AutumnLeaves, BlockTextureTile::AutumnLeaves,
        BlockTextureTile::AutumnLeaves, true, false, RenderLayer::Cutout);
    return registry;
}

}  // namespace Engine::Voxel

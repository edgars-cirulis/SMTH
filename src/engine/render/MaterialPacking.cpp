#include "MaterialPacking.hpp"

#include "engine/voxel/Materials.hpp"

#include <cmath>

namespace Engine::Render {
float srgbToLinear(float value) noexcept
{
    return value <= 0.04045f ? value / 12.92f : std::pow((value + 0.055f) / 1.055f, 2.4f);
}

namespace {
glm::vec4 linearColor(Voxel::Rgb color, float alpha)
{
    return { srgbToLinear(color.r), srgbToLinear(color.g), srgbToLinear(color.b), alpha };
}
}

MaterialBlock packMaterials()
{
    using namespace Voxel;
    MaterialBlock block;
    for (std::uint32_t tile = 0; tile < kBlockTileCount; ++tile) {
        const MaterialDef& def = kMaterials[tile];
        MaterialRecord& record = block.records[tile];
        const std::uint32_t flags = def.flags | static_cast<std::uint32_t>(surfaceDetail(static_cast<BlockTile>(tile)))
                                                    << kSurfaceDetailShift;
        const bool plant = tile >= kFirstPlantTile && tile <= kLastPlantTile;
        record.base0 = linearColor(def.base0, def.roughness);
        record.base1 = linearColor(def.base1, def.metallic);
        record.accent = linearColor(def.accent, def.featureRoughness);
        record.detail = linearColor(def.detail, def.featureMetallic);
        record.shape = { static_cast<float>(def.cells), def.variation, static_cast<float>(def.pattern),
                         plant ? spriteCoverage(static_cast<BlockTile>(tile)) : def.param };
        record.extra = { def.emissive, static_cast<float>(flags), def.bevel, def.relief };
    }
    for (std::uint32_t sprite = 0; sprite < kPlantTileCount; ++sprite) {
        const PlantSprite& source = kPlantSprites[sprite];
        for (int index = 0; index < kSpritePixels; ++index) {
            const auto word = static_cast<std::uint32_t>(index / 8);
            const auto shift = static_cast<std::uint32_t>((index % 8) * 4);
            glm::uvec4& vector = block.sprites[sprite * kSpriteVectors + word / 4];
            vector[static_cast<glm::length_t>(word % 4)] |= static_cast<std::uint32_t>(source.pixels[static_cast<std::size_t>(index)])
                                                            << shift;
        }
    }
    return block;
}
}

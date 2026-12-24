#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/MaterialPacking.hpp"
#include "engine/voxel/Materials.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

using namespace Engine;

namespace {
std::uint32_t spriteValue(const Render::MaterialBlock& block, std::uint32_t sprite, int x, int y)
{
    const auto index = static_cast<std::uint32_t>(y * Voxel::kSpriteSize + x);
    const std::uint32_t word = index / 8;
    const glm::uvec4& vector = block.sprites[sprite * Render::kSpriteVectors + word / 4];
    return (vector[static_cast<glm::length_t>(word % 4)] >> ((index % 8) * 4)) & 15u;
}
}

int main()
{
    assert(std::abs(Render::srgbToLinear(0.0f)) < 1e-7f);
    assert(std::abs(Render::srgbToLinear(1.0f) - 1.0f) < 1e-6f);
    assert(std::abs(Render::srgbToLinear(0.5f) - 0.2140f) < 1e-3f);

    const Render::MaterialBlock block = Render::packMaterials();
    for (std::uint32_t tile = 0; tile < Voxel::kBlockTileCount; ++tile) {
        const Voxel::MaterialDef& def = Voxel::kMaterials[tile];
        const Render::MaterialRecord& record = block.records[tile];
        const std::uint32_t flags = def.flags | static_cast<std::uint32_t>(Voxel::surfaceDetail(static_cast<Voxel::BlockTile>(tile)))
                                                    << Voxel::kSurfaceDetailShift;
        assert(record.shape.x == static_cast<float>(def.cells));
        assert(record.shape.z == static_cast<float>(def.pattern));
        assert(record.extra.x == def.emissive && record.extra.y == static_cast<float>(flags) && record.extra.z == def.bevel &&
               record.extra.w == def.relief);
        assert(record.base0.a == def.roughness && record.base1.a == def.metallic);
        assert(record.base0.r <= Render::srgbToLinear(def.base0.r) + 1e-6f);
    }
    assert(block.records[static_cast<std::size_t>(Voxel::BlockTile::Brick)].extra.w > 0.0f);

    for (std::uint32_t sprite = 0; sprite < Voxel::kPlantTileCount; ++sprite) {
        const Voxel::PlantSprite& source = Voxel::kPlantSprites[sprite];
        for (int y = 0; y < Voxel::kSpriteSize; ++y) {
            for (int x = 0; x < Voxel::kSpriteSize; ++x)
                assert(spriteValue(block, sprite, x, y) == source.at(x, y));
        }
        const auto tile = static_cast<std::size_t>(Voxel::kFirstPlantTile + sprite);
        assert(std::abs(block.records[tile].shape.w - Voxel::spriteCoverage(static_cast<Voxel::BlockTile>(tile))) < 1e-6f);
    }
    std::cout << "Packed " << sizeof(Render::MaterialBlock) << " bytes of materials.\n";
}

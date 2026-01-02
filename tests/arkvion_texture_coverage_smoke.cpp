#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/gfx/TgaImage.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/PackedVertex.hpp"

#include <array>
#include <cassert>
#include <cstdint>
#include <filesystem>
#include <iostream>

using namespace Engine;

int main()
{
    constexpr std::uint32_t populatedMaterialCount = 84;
    constexpr std::uint32_t atlasTileCount = Voxel::kAtlasColumns * Voxel::kAtlasRows;
    static_assert(Voxel::kAtlasWidth == 768);
    static_assert(Voxel::kAtlasHeight == 1056);
    static_assert(Voxel::Blocks::LastBlock == 86);
    static_assert(Voxel::detail::kBlockTable.size() == 87);
    static_assert(Voxel::kPackedMaxTile >= 83);

    std::array<bool, populatedMaterialCount> used{};
    for (Voxel::BlockId id = 0; id <= Voxel::Blocks::LastBlock; ++id) {
        assert(Voxel::isRegisteredBlock(id));
        const Voxel::BlockDefinition& block = Voxel::blockDefinition(id);
        assert(!block.name.empty());
        for (Voxel::BlockTile tile : { block.top, block.side, block.bottom }) {
            const auto index = static_cast<std::uint32_t>(tile);
            assert(index < atlasTileCount);
            assert(index < populatedMaterialCount);
            used[index] = true;
            Voxel::VoxelVertex vertex;
            vertex.textureTile = index;
            const Voxel::VoxelVertex decoded = Voxel::unpackVertex(Voxel::packVertex(vertex));
            assert(decoded.textureTile == index);
        }
    }

    assert(Voxel::blockDefinition(Voxel::Blocks::AetherCrystalOre).lightEmission == 7);
    assert(Voxel::blockDefinition(Voxel::Blocks::SnowyGrass).top == Voxel::BlockTile::SnowyGrass);
    assert(Voxel::kCreativeBlocks.size() == 78);

    const std::array files{
        std::filesystem::path("assets/textures/voxel_atlas_basecolor.tga"),
        std::filesystem::path("assets/textures/voxel_atlas_normal.tga"),
        std::filesystem::path("assets/textures/voxel_atlas_metalrough.tga"),
        std::filesystem::path("assets/textures/voxel_atlas_occlusion.tga"),
    };
    for (const auto& file : files) {
        const Gfx::RgbaImage image = Gfx::loadTga(file);
        assert(image.width == Voxel::kAtlasWidth);
        assert(image.height == Voxel::kAtlasHeight);
        assert(image.pixels.size() == std::size_t{ image.width } * image.height * 4);
        std::cout << file.string() << ": " << image.width << 'x' << image.height << '\n';
    }

    for (std::size_t index = 0; index < used.size(); ++index)
        assert(used[index] || index == static_cast<std::size_t>(Voxel::BlockTile::DarkStone));

    for (std::uint32_t tile = 0; tile < populatedMaterialCount; ++tile) {
        Voxel::VoxelVertex vertex;
        vertex.textureTile = tile;
        const auto decoded = Voxel::unpackVertex(Voxel::packVertex(vertex));
        assert(decoded.textureTile == tile);
    }

    std::cout << "Validated " << Voxel::detail::kBlockTable.size() - 1 << " block definitions and all four ARKVION atlas maps.\n";
}

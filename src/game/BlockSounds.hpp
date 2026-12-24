#pragma once

#include "engine/audio/SoundMaterial.hpp"
#include "engine/voxel/Blocks.hpp"

namespace Game {
constexpr Engine::Audio::SoundMaterial soundMaterialOf(Engine::Voxel::BlockTile tile) noexcept
{
    using Engine::Audio::SoundMaterial;
    using Engine::Voxel::BlockTile;
    if ((tile >= BlockTile::ShortGrass && tile <= BlockTile::Sapling) || tile == BlockTile::CactusSide || tile == BlockTile::CactusTop)
        return SoundMaterial::Leaves;
    if (tile >= BlockTile::WoolWhite && tile <= BlockTile::WoolBlack)
        return SoundMaterial::Cloth;
    if ((tile >= BlockTile::BirchPlanks && tile <= BlockTile::StrippedAcacia) ||
        (tile >= BlockTile::Ladder && tile <= BlockTile::DoorAcaciaUpper) || (tile >= BlockTile::Chest && tile <= BlockTile::DarkOakEnd))
        return SoundMaterial::Wood;
    if (tile >= BlockTile::IronBlock && tile <= BlockTile::DiamondBlock)
        return SoundMaterial::Metal;
    switch (tile) {
        case BlockTile::GrassTop:
        case BlockTile::GrassSide:
        case BlockTile::Moss:
        case BlockTile::PodzolTop:
        case BlockTile::PodzolSide:
        case BlockTile::DryGrassTop:
        case BlockTile::DryGrassSide:
        case BlockTile::HayBaleSide:
        case BlockTile::HayBaleTop:
            return SoundMaterial::Grass;
        case BlockTile::Dirt:
        case BlockTile::CoarseDirt:
        case BlockTile::Clay:
        case BlockTile::Mud:
            return SoundMaterial::Soil;
        case BlockTile::Gravel:
            return SoundMaterial::Gravel;
        case BlockTile::Sand:
        case BlockTile::RedSand:
            return SoundMaterial::Sand;
        case BlockTile::Snow:
        case BlockTile::SnowyGrass:
            return SoundMaterial::Snow;
        case BlockTile::Leaves:
        case BlockTile::AutumnLeaves:
        case BlockTile::PineLeaves:
        case BlockTile::CherryLeaves:
        case BlockTile::DarkOakLeaves:
            return SoundMaterial::Leaves;
        case BlockTile::WoodSide:
        case BlockTile::WoodEnd:
        case BlockTile::BirchBark:
        case BlockTile::PineBark:
        case BlockTile::CherryBark:
        case BlockTile::DarkOakBark:
        case BlockTile::OakPlanks:
        case BlockTile::DarkOakPlanks:
        case BlockTile::Bookshelf:
            return SoundMaterial::Wood;
        case BlockTile::CraftingTop:
        case BlockTile::CraftingSide:
            return SoundMaterial::Wood;
        case BlockTile::BedHead:
        case BlockTile::BedFoot:
        case BlockTile::BedSide:
            return SoundMaterial::Cloth;
        case BlockTile::Farmland:
            return SoundMaterial::Soil;
        case BlockTile::Lantern:
        case BlockTile::LanternHanging:
            return SoundMaterial::Metal;
        case BlockTile::Glass:
        case BlockTile::Glowstone:
        case BlockTile::SeaLantern:
        case BlockTile::Ice:
        case BlockTile::PackedIce:
            return SoundMaterial::Glass;
        default:
            return SoundMaterial::Stone;
    }
}

inline Engine::Audio::SoundMaterial soundMaterialOf(Engine::Voxel::BlockId id) noexcept
{
    return soundMaterialOf(Engine::Voxel::blockDefinition(id).top);
}
}

#pragma once

#include <cstddef>
#include <cstdint>

namespace Engine::Audio {
enum class SoundMaterial : std::uint8_t {
    Grass,
    Soil,
    Gravel,
    Sand,
    Snow,
    Stone,
    Wood,
    Leaves,
    Cloth,
    Metal,
    Glass,
};

inline constexpr std::size_t kSoundMaterialCount = static_cast<std::size_t>(SoundMaterial::Glass) + 1;
}

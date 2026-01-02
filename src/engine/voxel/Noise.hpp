#pragma once

#include <array>
#include <cstdint>
#include <initializer_list>
#include <vector>

namespace Engine::Voxel {
constexpr std::uint32_t mixBits(std::uint32_t hash) noexcept
{
    hash ^= hash >> 16;
    hash *= 0x7feb352du;
    hash ^= hash >> 15;
    hash *= 0x846ca68bu;
    hash ^= hash >> 16;
    return hash;
}

constexpr std::uint32_t hashCoords(std::uint32_t seed, int x, int y, int z) noexcept
{
    std::uint32_t hash = seed;
    hash = mixBits(hash ^ (static_cast<std::uint32_t>(x) * 0x8da6b343u));
    hash = mixBits(hash ^ (static_cast<std::uint32_t>(y) * 0xd8163841u));
    hash = mixBits(hash ^ (static_cast<std::uint32_t>(z) * 0xcb1ab31fu));
    return hash;
}

constexpr float unitFloat(std::uint32_t hash) noexcept
{
    return static_cast<float>(hash >> 8) * (1.0f / 16777216.0f);
}

class PerlinNoise {
   public:
    PerlinNoise() = default;
    explicit PerlinNoise(std::uint64_t seed);

    double sample(double x, double y, double z) const noexcept;
    double sample(double x, double z) const noexcept { return sample(x, 0.0, z); }

   private:
    std::array<std::uint8_t, 512> permutation{};
    double offsetX = 0.0;
    double offsetY = 0.0;
    double offsetZ = 0.0;
};

class FractalNoise {
   public:
    FractalNoise() = default;
    FractalNoise(std::uint64_t seed, int octaves, double wavelength, double gain, double persistence = 0.5);

    double sample(double x, double y, double z, double stretchY = 1.0) const noexcept;
    double sample(double x, double z) const noexcept { return sample(x, 0.0, z); }

   private:
    std::vector<PerlinNoise> octaveNoise;
    std::vector<double> amplitudes;
    double baseFrequency = 1.0;
    double scale = 1.0;
};

class OctaveNoise {
   public:
    OctaveNoise() = default;
    OctaveNoise(std::uint64_t seed, double firstWavelength, std::initializer_list<double> amplitudes, double deviation);

    double sample(double x, double y, double z, double stretchY = 1.0) const noexcept;
    double sample(double x, double z) const noexcept { return sample(x, 0.0, z); }

   private:
    struct Octave {
        PerlinNoise noise;
        double weight = 0.0;
        double frequency = 0.0;
    };
    std::vector<Octave> octaves;
};
}

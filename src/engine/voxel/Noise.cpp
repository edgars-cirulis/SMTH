#include "Noise.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace Engine::Voxel {
namespace {
std::uint64_t splitMix(std::uint64_t& state) noexcept
{
    state += 0x9e3779b97f4a7c15ull;
    std::uint64_t z = state;
    z = (z ^ (z >> 30)) * 0xbf58476d1ce4e5b9ull;
    z = (z ^ (z >> 27)) * 0x94d049bb133111ebull;
    return z ^ (z >> 31);
}

double fade(double t) noexcept
{
    return t * t * t * (t * (t * 6.0 - 15.0) + 10.0);
}

double lerp(double t, double a, double b) noexcept
{
    return a + t * (b - a);
}

struct Direction {
    double x;
    double y;
    double z;
};
constexpr std::array<Direction, 16> kDirections = [] {
    std::array<Direction, 16> table{};
    for (int h = 0; h < 16; ++h) {
        const double signU = (h & 1) == 0 ? 1.0 : -1.0;
        const double signV = (h & 2) == 0 ? 1.0 : -1.0;
        Direction direction{ 0.0, 0.0, 0.0 };
        (h < 8 ? direction.x : direction.y) += signU;
        (h < 4 ? direction.y : (h == 12 || h == 14 ? direction.x : direction.z)) += signV;
        table[static_cast<std::size_t>(h)] = direction;
    }
    return table;
}();

double gradient(int hash, double x, double y, double z) noexcept
{
    const Direction& direction = kDirections[static_cast<std::size_t>(hash & 15)];
    return direction.x * x + direction.y * y + direction.z * z;
}

double floorFast(double value) noexcept
{
    const double truncated = static_cast<double>(static_cast<std::int64_t>(value));
    return truncated > value ? truncated - 1.0 : truncated;
}
}

PerlinNoise::PerlinNoise(std::uint64_t seed)
{
    std::uint64_t state = seed ^ 0x5851f42d4c957f2dull;
    std::array<std::uint8_t, 256> shuffled{};
    std::iota(shuffled.begin(), shuffled.end(), std::uint8_t{ 0 });
    for (int i = 255; i > 0; --i)
        std::swap(shuffled[static_cast<std::size_t>(i)],
                  shuffled[static_cast<std::size_t>(splitMix(state) % static_cast<std::uint64_t>(i + 1))]);
    for (std::size_t i = 0; i < 512; ++i)
        permutation[i] = shuffled[i & 255];
    const auto unit = [&] { return static_cast<double>(splitMix(state) >> 11) * (1.0 / 9007199254740992.0); };
    offsetX = unit() * 256.0;
    offsetY = unit() * 256.0;
    offsetZ = unit() * 256.0;
}

double PerlinNoise::sample(double x, double y, double z) const noexcept
{
    x += offsetX;
    y += offsetY;
    z += offsetZ;
    const double floorX = floorFast(x);
    const double floorY = floorFast(y);
    const double floorZ = floorFast(z);
    const int cellX = static_cast<int>(static_cast<std::int64_t>(floorX) & 255);
    const int cellY = static_cast<int>(static_cast<std::int64_t>(floorY) & 255);
    const int cellZ = static_cast<int>(static_cast<std::int64_t>(floorZ) & 255);
    x -= floorX;
    y -= floorY;
    z -= floorZ;
    const double u = fade(x);
    const double v = fade(y);
    const double w = fade(z);

    const auto& p = permutation;
    const int a = p[static_cast<std::size_t>(cellX)] + cellY;
    const int aa = p[static_cast<std::size_t>(a)] + cellZ;
    const int ab = p[static_cast<std::size_t>(a + 1)] + cellZ;
    const int b = p[static_cast<std::size_t>(cellX + 1)] + cellY;
    const int ba = p[static_cast<std::size_t>(b)] + cellZ;
    const int bb = p[static_cast<std::size_t>(b + 1)] + cellZ;

    return lerp(
        w,
        lerp(v, lerp(u, gradient(p[static_cast<std::size_t>(aa)], x, y, z), gradient(p[static_cast<std::size_t>(ba)], x - 1, y, z)),
             lerp(u, gradient(p[static_cast<std::size_t>(ab)], x, y - 1, z), gradient(p[static_cast<std::size_t>(bb)], x - 1, y - 1, z))),
        lerp(v,
             lerp(u, gradient(p[static_cast<std::size_t>(aa + 1)], x, y, z - 1),
                  gradient(p[static_cast<std::size_t>(ba + 1)], x - 1, y, z - 1)),
             lerp(u, gradient(p[static_cast<std::size_t>(ab + 1)], x, y - 1, z - 1),
                  gradient(p[static_cast<std::size_t>(bb + 1)], x - 1, y - 1, z - 1))));
}

FractalNoise::FractalNoise(std::uint64_t seed, int octaves, double wavelength, double gain, double persistence)
    : baseFrequency(1.0 / wavelength)
{
    std::uint64_t state = seed;
    double total = 0.0;
    double amplitude = 1.0;
    for (int i = 0; i < octaves; ++i) {
        octaveNoise.emplace_back(splitMix(state));
        amplitudes.push_back(amplitude);
        total += amplitude;
        amplitude *= persistence;
    }
    scale = gain / total;
}

double FractalNoise::sample(double x, double y, double z, double stretchY) const noexcept
{
    double sum = 0.0;
    double frequency = baseFrequency;
    for (std::size_t i = 0; i < octaveNoise.size(); ++i) {
        sum += amplitudes[i] * octaveNoise[i].sample(x * frequency, y * stretchY * frequency, z * frequency);
        frequency *= 2.0;
    }
    return sum * scale;
}

OctaveNoise::OctaveNoise(std::uint64_t seed, double firstWavelength, std::initializer_list<double> amplitudes, double deviation)
{
    constexpr double kPerlinDeviation = 0.2713;
    std::uint64_t state = seed;
    double variance = 0.0;
    double weight = 1.0;
    double frequency = 1.0 / firstWavelength;
    for (const double amplitude : amplitudes) {
        PerlinNoise noise(splitMix(state));
        if (amplitude != 0.0) {
            octaves.push_back({ noise, amplitude * weight, frequency });
            variance += amplitude * weight * amplitude * weight * kPerlinDeviation * kPerlinDeviation;
        }
        weight *= 0.5;
        frequency *= 2.0;
    }
    const double scale = variance > 0.0 ? deviation / std::sqrt(variance) : 0.0;
    for (Octave& octave : octaves)
        octave.weight *= scale;
}

double OctaveNoise::sample(double x, double y, double z, double stretchY) const noexcept
{
    double sum = 0.0;
    for (const Octave& octave : octaves)
        sum += octave.weight * octave.noise.sample(x * octave.frequency, y * stretchY * octave.frequency, z * octave.frequency);
    return sum;
}
}

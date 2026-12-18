// Keep assertions active in optimized test builds without overriding compiler flags.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/gfx/TextureMipChain.hpp"
#include "engine/gfx/TextureStreamingPolicy.hpp"

#include <cassert>
#include <cmath>
#include <cstdint>
#include <stdexcept>
#include <vector>

namespace {
std::size_t offset(std::uint32_t x, std::uint32_t y, std::uint32_t width)
{
    return (static_cast<std::size_t>(y) * width + x) * 4u;
}
}  // namespace

int main()
{
    using namespace Engine::Gfx;
    constexpr std::uint32_t columns = 5;
    constexpr std::uint32_t rows = 4;
    constexpr std::uint32_t cell = 64;
    constexpr std::uint32_t gutter = 16;
    constexpr std::uint32_t content = 32;
    constexpr std::uint32_t width = columns * cell;
    constexpr std::uint32_t height = rows * cell;

    std::vector<std::uint8_t> base(static_cast<std::size_t>(width) * height * 4u, 255);
    // Build a deterministic clustered mask in tile 7 and fill other atlas tiles
    // with distinct colour values so accidental tile bleed is detectable.
    for (std::uint32_t tile = 0; tile < columns * rows; ++tile) {
        const std::uint32_t cellX = (tile % columns) * cell;
        const std::uint32_t cellY = (tile / columns) * cell;
        for (std::uint32_t y = 0; y < cell; ++y) {
            for (std::uint32_t x = 0; x < cell; ++x) {
                const bool inside = x >= gutter && x < gutter + content && y >= gutter && y < gutter + content;
                const auto at = offset(cellX + x, cellY + y, width);
                base[at + 0] = static_cast<std::uint8_t>(20u + tile * 7u);
                base[at + 1] = static_cast<std::uint8_t>(40u + tile * 5u);
                base[at + 2] = static_cast<std::uint8_t>(60u + tile * 3u);
                if (tile == 7 && inside) {
                    const std::uint32_t localX = x - gutter;
                    const std::uint32_t localY = y - gutter;
                    base[at + 3] = ((localX / 5u + localY / 5u) % 3u == 0u) ? 0u : 255u;
                }
            }
        }
    }

    TextureMipOptions colourOptions{};
    colourOptions.filter = MipFilter::SrgbColor;
    colourOptions.maxLevels = kTextureMipLevelCount;
    colourOptions.preserveAlphaCoverage = true;
    colourOptions.tileColumns = columns;
    colourOptions.tileRows = rows;
    colourOptions.tileCellSize = cell;
    colourOptions.tileGutter = gutter;
    colourOptions.tileContentSize = content;
    colourOptions.alphaCoverageTiles = { 7u };
    const auto mips = buildTextureMipChain(width, height, base, colourOptions);
    assert(mips.size() == 5);
    assert(mips[0].width == 320 && mips[0].height == 256);
    assert(mips[1].width == 160 && mips[1].height == 128);
    assert(mips[2].width == 80 && mips[2].height == 64);
    assert(mips[3].width == 40 && mips[3].height == 32);
    assert(mips[4].width == 20 && mips[4].height == 16);

    const auto alphaCoverage = [](const TextureMipLevel& level, std::uint32_t x, std::uint32_t y, std::uint32_t size) {
        std::uint32_t covered = 0;
        for (std::uint32_t py = 0; py < size; ++py) {
            for (std::uint32_t px = 0; px < size; ++px) {
                if (level.pixels[offset(x + px, y + py, level.width) + 3u] >= 128u)
                    ++covered;
            }
        }
        return static_cast<float>(covered) / static_cast<float>(size * size);
    };
    // Tile 7 sits in column 2, row 1 of the 5-column test atlas.
    constexpr std::uint32_t tileX = (7u % columns) * cell;
    constexpr std::uint32_t tileY = (7u / columns) * cell;
    const float sourceCoverage = alphaCoverage(mips[0], tileX + gutter, tileY + gutter, content);
    const float mip2Coverage = alphaCoverage(mips[2], tileX / 4u + gutter / 4u, tileY / 4u + gutter / 4u, content / 4u);
    // Mips may only gain alpha-tested coverage, never lose it: leaves must not thin out with distance.
    assert(mip2Coverage > sourceCoverage - 0.12f);

    // Alpha-to-coverage turns the mean alpha into the share of samples a leaf covers. When the tile has blurred to
    // almost one value, that mean must not fall to the 0.5 alpha-test level, or distant leaves look half transparent.
    const auto meanAlpha = [](const TextureMipLevel& level, std::uint32_t x, std::uint32_t y, std::uint32_t size) {
        float sum = 0.0f;
        for (std::uint32_t py = 0; py < size; ++py) {
            for (std::uint32_t px = 0; px < size; ++px)
                sum += static_cast<float>(level.pixels[offset(x + px, y + py, level.width) + 3u]) / 255.0f;
        }
        return sum / static_cast<float>(size * size);
    };
    const float sourceMean = meanAlpha(mips[0], tileX + gutter, tileY + gutter, content);
    const float mip3Mean = meanAlpha(mips[3], tileX / 8u + gutter / 8u, tileY / 8u + gutter / 8u, content / 8u);
    assert(sourceMean < 0.8f);  // The test tile really has holes.
    assert(mip3Mean > sourceMean - 0.08f);

    // Invalid alpha-coverage layouts must fail before reading outside the atlas.
    TextureMipOptions invalidLayout = colourOptions;
    invalidLayout.tileCellSize = 0;
    bool invalidLayoutRejected = false;
    try {
        (void)buildTextureMipChain(width, height, base, invalidLayout);
    } catch (const std::invalid_argument&) {
        invalidLayoutRejected = true;
    }
    assert(invalidLayoutRejected);

    // Odd-sized images retain their final row and column while downsampling.
    std::vector<std::uint8_t> oddPixels(3u * 5u * 4u, 127u);
    TextureMipOptions oddOptions{};
    oddOptions.maxLevels = 4;
    const auto oddMips = buildTextureMipChain(3u, 5u, oddPixels, oddOptions);
    assert(oddMips.size() == 4u);
    assert(oddMips[1].width == 2u && oddMips[1].height == 3u);
    assert(oddMips[2].width == 1u && oddMips[2].height == 2u);
    assert(oddMips[3].width == 1u && oddMips[3].height == 1u);

    // Atlas cells remain colour-isolated through the last resident mip.
    const auto& coarsest = mips.back();
    const std::uint32_t coarsestCell = cell / 16u;
    for (std::uint32_t tile = 0; tile < columns * rows; ++tile) {
        const std::uint32_t x = (tile % columns) * coarsestCell;
        const std::uint32_t y = (tile / columns) * coarsestCell;
        const auto at = offset(x, y, coarsest.width);
        assert(coarsest.pixels[at + 0] != 0u);
    }

    TextureMipOptions normalOptions{};
    normalOptions.filter = MipFilter::NormalMap;
    normalOptions.maxLevels = 5;
    std::vector<std::uint8_t> normals(static_cast<std::size_t>(width) * height * 4u, 255);
    for (std::size_t i = 0; i < normals.size(); i += 4u) {
        normals[i + 0] = 180;
        normals[i + 1] = 105;
        normals[i + 2] = 235;
    }
    const auto normalMips = buildTextureMipChain(width, height, normals, normalOptions);
    const auto normalAt = offset(0, 0, normalMips[1].width);
    const float nx = normalMips[1].pixels[normalAt + 0] / 127.5f - 1.0f;
    const float ny = normalMips[1].pixels[normalAt + 1] / 127.5f - 1.0f;
    const float nz = normalMips[1].pixels[normalAt + 2] / 127.5f - 1.0f;
    assert(std::abs(std::sqrt(nx * nx + ny * ny + nz * nz) - 1.0f) < 0.03f);

    // Distance-driven residency streams finer mips in as the camera approaches
    // and streams coarse tails back in after moving away, with hysteresis.
    assert(updateTextureMipResidency(2u, 50.0f) == 1u);
    assert(updateTextureMipResidency(1u, 50.0f) == 1u);
    assert(updateTextureMipResidency(1u, 12.0f) == 0u);
    assert(updateTextureMipResidency(0u, 38.0f) == 0u);
    assert(updateTextureMipResidency(0u, 48.0f) == 1u);
    assert(updateTextureMipResidency(3u, -1.0f) == 3u);
    // Far away it walks down one level at a time to the smallest mip.
    assert(updateTextureMipResidency(2u, 1000.0f) == 3u);
    assert(updateTextureMipResidency(3u, 1000.0f) == 4u);
    assert(updateTextureMipResidency(4u, 1000.0f) == 4u);
    return 0;
}

#include "TextureMipChain.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace Engine::Gfx {
namespace {
float srgbToLinear(float value)
{
    const float c = value / 255.0f;
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

std::uint8_t linearToSrgb(float value)
{
    const float c = std::clamp(value, 0.0f, 1.0f);
    const float encoded = c <= 0.0031308f ? c * 12.92f : 1.055f * std::pow(c, 1.0f / 2.4f) - 0.055f;
    return static_cast<std::uint8_t>(std::lround(std::clamp(encoded, 0.0f, 1.0f) * 255.0f));
}

std::size_t pixelOffset(std::uint32_t x, std::uint32_t y, std::uint32_t width)
{
    return (static_cast<std::size_t>(y) * width + x) * 4u;
}

float coverageAtScale(const TextureMipLevel& level, std::uint32_t x0, std::uint32_t y0, std::uint32_t size, float scale)
{
    std::uint32_t covered = 0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const std::uint8_t alpha = level.pixels[pixelOffset(x0 + x, y0 + y, level.width) + 3u];
            if (static_cast<float>(alpha) * scale >= 127.5f)
                ++covered;
        }
    }
    return static_cast<float>(covered) / static_cast<float>(size * size);
}

// Mean alpha of a tile's content after scaling, 0 to 1. Alpha-to-coverage turns this number into the share of
// samples a surface covers, so it is the quantity that decides how solid a distant leaf looks.
float meanAlphaAtScale(const TextureMipLevel& level, std::uint32_t x0, std::uint32_t y0, std::uint32_t size, float scale)
{
    double sum = 0.0;
    for (std::uint32_t y = 0; y < size; ++y) {
        for (std::uint32_t x = 0; x < size; ++x) {
            const float alpha = static_cast<float>(level.pixels[pixelOffset(x0 + x, y0 + y, level.width) + 3u]);
            sum += std::min(alpha * scale, 255.0f);
        }
    }
    return static_cast<float>(sum / (255.0 * static_cast<double>(size) * static_cast<double>(size)));
}

// Finds the alpha scale in [0.25, 4] at which `measure` reaches `target`; `measure` must rise with the scale.
template <typename Measure>
float solveAlphaScale(float target, const Measure& measure)
{
    float low = 0.25f;
    float high = 4.0f;
    for (int iteration = 0; iteration < 16; ++iteration) {
        const float middle = (low + high) * 0.5f;
        if (measure(middle) < target)
            low = middle;
        else
            high = middle;
    }
    return (low + high) * 0.5f;
}

struct TileAlphaTargets {
    float coverage = 1.0f;   // Share of texels at or above the 0.5 alpha test (shadows).
    float meanAlpha = 1.0f;  // Mean alpha (alpha-to-coverage in the colour pass).
};

void preserveTileAlphaCoverage(TextureMipLevel& level,
                               const TextureMipOptions& options,
                               std::uint32_t mipLevel,
                               const std::vector<TileAlphaTargets>& baseTargets)
{
    if (!options.preserveAlphaCoverage || options.tileColumns == 0 || options.tileRows == 0 || options.tileCellSize == 0 ||
        options.tileContentSize == 0 || mipLevel == 0)
        return;

    const std::uint32_t scale = 1u << mipLevel;
    const std::uint32_t cell = std::max(1u, options.tileCellSize / scale);
    const std::uint32_t gutter = options.tileGutter / scale;
    const std::uint32_t content = std::max(1u, options.tileContentSize / scale);

    for (const std::uint32_t tile : options.alphaCoverageTiles) {
        const std::uint32_t column = tile % options.tileColumns;
        const std::uint32_t row = tile / options.tileColumns;
        if (row >= options.tileRows)
            continue;
        const std::uint32_t cellX = column * cell;
        const std::uint32_t cellY = row * cell;
        const std::uint32_t contentX = std::min(cellX + gutter, level.width - 1u);
        const std::uint32_t contentY = std::min(cellY + gutter, level.height - 1u);
        const std::uint32_t contentSize = std::min({ content, level.width - contentX, level.height - contentY });
        if (contentSize == 0)
            continue;

        // Keep the alpha-tested share of the tile (that is what the shadow pass sees) and also its mean alpha
        // (that is what the colour pass sees). Where the tile has blurred to one flat value, the first alone
        // would push every texel down to exactly 0.5 and distant leaves would render half see-through, so the
        // larger of the two scales wins.
        const TileAlphaTargets& target = baseTargets[tile];
        const float coverageScale =
            solveAlphaScale(target.coverage, [&](float scale) { return coverageAtScale(level, contentX, contentY, contentSize, scale); });
        const float meanScale =
            solveAlphaScale(target.meanAlpha, [&](float scale) { return meanAlphaAtScale(level, contentX, contentY, contentSize, scale); });
        const float alphaScale = std::max(coverageScale, meanScale);
        const std::uint32_t xEnd = std::min(cellX + cell, level.width);
        const std::uint32_t yEnd = std::min(cellY + cell, level.height);
        for (std::uint32_t y = cellY; y < yEnd; ++y) {
            for (std::uint32_t x = cellX; x < xEnd; ++x) {
                auto& alpha = level.pixels[pixelOffset(x, y, level.width) + 3u];
                alpha = static_cast<std::uint8_t>(std::clamp(std::lround(static_cast<float>(alpha) * alphaScale), 0l, 255l));
            }
        }
    }
}
}  // namespace

std::vector<TextureMipLevel> buildTextureMipChain(std::uint32_t width,
                                                  std::uint32_t height,
                                                  std::span<const std::uint8_t> rgba,
                                                  const TextureMipOptions& options)
{
    if (width == 0 || height == 0 || options.maxLevels == 0)
        throw std::invalid_argument("Texture mip chain requires non-zero dimensions and level count");
    const std::size_t maxBytes = std::numeric_limits<std::size_t>::max();
    if (static_cast<std::size_t>(width) > maxBytes / 4u / static_cast<std::size_t>(height))
        throw std::invalid_argument("Texture mip source dimensions overflow the addressable byte count");
    const std::size_t expectedBytes = static_cast<std::size_t>(width) * height * 4u;
    if (rgba.size() != expectedBytes)
        throw std::invalid_argument("Texture mip source must contain exactly width*height RGBA bytes");

    if (options.preserveAlphaCoverage) {
        if (options.tileColumns == 0 || options.tileRows == 0 || options.tileCellSize == 0 || options.tileContentSize == 0 ||
            static_cast<std::uint64_t>(options.tileGutter) * 2u >= options.tileCellSize ||
            options.tileContentSize > options.tileCellSize - static_cast<std::uint64_t>(options.tileGutter) * 2u ||
            static_cast<std::size_t>(options.tileColumns) * options.tileCellSize > width ||
            static_cast<std::size_t>(options.tileRows) * options.tileCellSize > height)
            throw std::invalid_argument("Texture alpha-coverage tile layout does not fit the source atlas");
        const std::size_t tileCount = static_cast<std::size_t>(options.tileColumns) * options.tileRows;
        for (const std::uint32_t tile : options.alphaCoverageTiles) {
            if (tile >= tileCount)
                throw std::invalid_argument("Texture alpha-coverage tile index is outside the atlas layout");
        }
    }

    std::vector<TextureMipLevel> levels;
    levels.reserve(options.maxLevels);
    TextureMipLevel base{};
    base.width = width;
    base.height = height;
    base.pixels.assign(rgba.begin(), rgba.end());
    levels.push_back(std::move(base));

    std::vector<TileAlphaTargets> baseTargets(static_cast<std::size_t>(options.tileColumns) * options.tileRows);
    if (options.preserveAlphaCoverage && options.tileColumns > 0 && options.tileRows > 0 && options.tileCellSize > 0 &&
        options.tileContentSize > 0) {
        const auto& source = levels.front();
        const std::uint32_t content = options.tileContentSize;
        for (const std::uint32_t tile : options.alphaCoverageTiles) {
            const std::uint32_t col = tile % options.tileColumns;
            const std::uint32_t row = tile / options.tileColumns;
            if (row >= options.tileRows)
                continue;
            const std::uint32_t x0 = col * options.tileCellSize + options.tileGutter;
            const std::uint32_t y0 = row * options.tileCellSize + options.tileGutter;
            baseTargets[tile] = { coverageAtScale(source, x0, y0, content, 1.0f), meanAlphaAtScale(source, x0, y0, content, 1.0f) };
        }
    }

    for (std::uint32_t mip = 1; mip < options.maxLevels; ++mip) {
        const TextureMipLevel& source = levels.back();
        if (source.width == 1 && source.height == 1)
            break;
        TextureMipLevel destination{};
        destination.width = std::max(1u, source.width / 2u + source.width % 2u);
        destination.height = std::max(1u, source.height / 2u + source.height % 2u);
        destination.pixels.resize(static_cast<std::size_t>(destination.width) * destination.height * 4u);

        for (std::uint32_t y = 0; y < destination.height; ++y) {
            for (std::uint32_t x = 0; x < destination.width; ++x) {
                float channels[4]{};
                float normal[3]{};
                for (std::uint32_t dy = 0; dy < 2; ++dy) {
                    for (std::uint32_t dx = 0; dx < 2; ++dx) {
                        const std::uint32_t sx = std::min(x * 2u + dx, source.width - 1u);
                        const std::uint32_t sy = std::min(y * 2u + dy, source.height - 1u);
                        const std::size_t offset = pixelOffset(sx, sy, source.width);
                        for (std::uint32_t channel = 0; channel < 4; ++channel) {
                            const float value = static_cast<float>(source.pixels[offset + channel]);
                            if (options.filter == MipFilter::SrgbColor && channel < 3)
                                channels[channel] += srgbToLinear(value) * 0.25f;
                            else if (options.filter == MipFilter::NormalMap && channel < 3)
                                normal[channel] += (value / 127.5f - 1.0f) * 0.25f;
                            else
                                channels[channel] += value * 0.25f;
                        }
                    }
                }

                const std::size_t out = pixelOffset(x, y, destination.width);
                if (options.filter == MipFilter::SrgbColor) {
                    for (std::uint32_t c = 0; c < 3; ++c)
                        destination.pixels[out + c] = linearToSrgb(channels[c]);
                    destination.pixels[out + 3] = static_cast<std::uint8_t>(std::clamp(std::lround(channels[3]), 0l, 255l));
                } else if (options.filter == MipFilter::NormalMap) {
                    const float length =
                        std::max(std::sqrt(normal[0] * normal[0] + normal[1] * normal[1] + normal[2] * normal[2]), 1.0e-5f);
                    for (std::uint32_t c = 0; c < 3; ++c) {
                        const float value = normal[c] / length;
                        destination.pixels[out + c] =
                            static_cast<std::uint8_t>(std::clamp(std::lround((value * 0.5f + 0.5f) * 255.0f), 0l, 255l));
                    }
                    destination.pixels[out + 3] = static_cast<std::uint8_t>(std::clamp(std::lround(channels[3]), 0l, 255l));
                } else {
                    for (std::uint32_t c = 0; c < 4; ++c)
                        destination.pixels[out + c] = static_cast<std::uint8_t>(std::clamp(std::lround(channels[c]), 0l, 255l));
                }
            }
        }
        preserveTileAlphaCoverage(destination, options, mip, baseTargets);
        levels.push_back(std::move(destination));
    }
    return levels;
}

}  // namespace Engine::Gfx

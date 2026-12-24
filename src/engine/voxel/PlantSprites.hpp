#pragma once

#include "Blocks.hpp"

#include <array>
#include <cstdint>

namespace Engine::Voxel {
inline constexpr int kSpriteSize = 16;
inline constexpr int kSpritePixels = kSpriteSize * kSpriteSize;

struct PlantSprite {
    std::array<std::uint8_t, kSpritePixels> pixels{};

    constexpr std::uint8_t at(int x, int y) const
    {
        if (x < 0 || x >= kSpriteSize || y < 0 || y >= kSpriteSize)
            return 0;
        return pixels[static_cast<std::size_t>(y * kSpriteSize + x)];
    }

    constexpr void set(int x, int y, std::uint8_t color)
    {
        if (x >= 0 && x < kSpriteSize && y >= 0 && y < kSpriteSize)
            pixels[static_cast<std::size_t>(y * kSpriteSize + x)] = color;
    }

    constexpr int covered() const
    {
        int count = 0;
        for (std::uint8_t pixel : pixels)
            count += pixel != 0 ? 1 : 0;
        return count;
    }
};

namespace detail {
inline constexpr std::uint8_t kBase = 1;
inline constexpr std::uint8_t kShade = 2;
inline constexpr std::uint8_t kAccent = 3;
inline constexpr std::uint8_t kDetail = 4;

constexpr int abs(int value)
{
    return value < 0 ? -value : value;
}

constexpr std::uint32_t nextRandom(std::uint32_t& state)
{
    state = state * 1664525u + 1013904223u;
    return state >> 16;
}

constexpr void drawLine(PlantSprite& sprite, int x0, int y0, int x1, int y1, std::uint8_t color)
{
    const int dx = abs(x1 - x0);
    const int dy = abs(y1 - y0);
    const int stepX = x0 < x1 ? 1 : -1;
    const int stepY = y0 < y1 ? 1 : -1;
    int error = dx - dy;
    for (;;) {
        sprite.set(x0, y0, color);
        if (x0 == x1 && y0 == y1)
            break;
        const int doubled = 2 * error;
        if (doubled > -dy) {
            error -= dy;
            x0 += stepX;
        }
        if (doubled < dx) {
            error += dx;
            y0 += stepY;
        }
    }
}

constexpr PlantSprite grassBlades(int minHeight, int spread, std::uint32_t seed)
{
    PlantSprite sprite;
    std::uint32_t state = seed;
    for (int root = 1; root < kSpriteSize - 1; root += 2) {
        const int height = minHeight + static_cast<int>(nextRandom(state) % static_cast<std::uint32_t>(spread));
        const int outward = root < kSpriteSize / 2 ? -1 : 1;
        const int lean = outward * static_cast<int>(nextRandom(state) % 4) + static_cast<int>(nextRandom(state) % 3) - 1;
        const std::uint8_t body = nextRandom(state) % 3 == 0 ? kShade : kBase;
        int previous = root;
        for (int y = 0; y < height; ++y) {
            const int x = root + lean * y * y / (height * height);
            const int step = x > previous ? 1 : -1;
            for (; previous != x; previous += step)
                sprite.set(previous, y, kShade);
            sprite.set(x, y, 3 * y >= 2 * height ? kShade : body);
            if (3 * y < height)
                sprite.set(x + 1, y, kBase);
        }
    }
    return sprite;
}

constexpr PlantSprite fern()
{
    constexpr int widths[14] = { 0, 2, 3, 4, 5, 6, 6, 6, 5, 5, 4, 3, 2, 1 };
    PlantSprite sprite;
    for (int y = 0; y < 14; ++y) {
        sprite.set(7, y, kShade);
        sprite.set(8, y, kShade);
        for (int d = 1; d <= widths[y]; ++d) {
            if (d > 1 && (d + y) % 2 != 0)
                continue;
            const int droop = d / 3;
            const std::uint8_t color = d == widths[y] ? kShade : kBase;
            sprite.set(7 - d, y - droop, color);
            sprite.set(8 + d, y - droop, color);
        }
    }
    return sprite;
}

enum class Bloom { Round, Poppy, Star, Daisy, Sphere, Tulip };

constexpr PlantSprite flower(int stemHeight, int radius, Bloom bloom, std::uint32_t seed)
{
    PlantSprite sprite;
    std::uint32_t state = seed;
    for (int y = 0; y < stemHeight; ++y)
        sprite.set(7, y, kBase);
    sprite.set(6, 2, kShade);
    sprite.set(5, 3, kShade);
    sprite.set(8, 4, kShade);
    sprite.set(9, 5, kShade);

    const int cy = stemHeight + 1;
    for (int dy = -radius; dy <= radius; ++dy) {
        for (int dx = -radius; dx <= radius; ++dx) {
            const int x = 7 + dx;
            const int y = cy + dy;
            const int round = dx * dx + dy * dy;
            switch (bloom) {
                case Bloom::Round:
                    if (round <= radius * radius + 1)
                        sprite.set(x, y, dx == 0 && dy == 0 ? kDetail : kAccent);
                    break;
                case Bloom::Poppy:
                    if (round <= radius * radius + 1)
                        sprite.set(x, y, round <= 1 ? kDetail : kAccent);
                    break;
                case Bloom::Star:
                    if (dx == 0 || dy == 0 || abs(dx) == abs(dy))
                        sprite.set(x, y, abs(dx) + abs(dy) <= 1 ? kDetail : kAccent);
                    break;
                case Bloom::Daisy:
                    if (round <= radius * radius + 1)
                        sprite.set(x, y, abs(dx) <= 1 && abs(dy) <= 1 ? kDetail : kAccent);
                    break;
                case Bloom::Sphere:
                    if (round <= radius * radius + 1)
                        sprite.set(x, y, nextRandom(state) % 3 == 0 ? kDetail : kAccent);
                    break;
                case Bloom::Tulip:
                    break;
            }
        }
    }
    if (bloom == Bloom::Tulip) {
        for (int dx = -1; dx <= 1; ++dx)
            sprite.set(7 + dx, stemHeight, kAccent);
        for (int dx = -2; dx <= 2; ++dx)
            sprite.set(7 + dx, stemHeight + 1, abs(dx) == 2 ? kDetail : kAccent);
        for (int dx = -2; dx <= 2; ++dx)
            sprite.set(7 + dx, stemHeight + 2, dx == 0 ? 0 : kAccent);
        sprite.set(5, stemHeight + 3, kDetail);
        sprite.set(9, stemHeight + 3, kDetail);
        sprite.set(7, stemHeight + 3, kDetail);
    }
    return sprite;
}

constexpr PlantSprite deadBush()
{
    PlantSprite sprite;
    drawLine(sprite, 7, 0, 7, 7, kBase);
    drawLine(sprite, 7, 3, 3, 8, kBase);
    drawLine(sprite, 7, 5, 11, 11, kBase);
    drawLine(sprite, 7, 7, 6, 13, kShade);
    drawLine(sprite, 4, 6, 1, 8, kShade);
    drawLine(sprite, 10, 8, 14, 9, kShade);
    drawLine(sprite, 9, 9, 10, 14, kShade);
    return sprite;
}

constexpr void mushroom(PlantSprite& sprite, int x, int stemHeight, int capHalfWidth, bool spots)
{
    for (int y = 0; y < stemHeight; ++y) {
        sprite.set(x, y, kBase);
        sprite.set(x + 1, y, kShade);
    }
    for (int row = 0; row < 3; ++row) {
        const int half = capHalfWidth - row;
        for (int dx = -half + 1; dx <= half; ++dx)
            sprite.set(x + dx, stemHeight + row, kAccent);
    }
    if (spots) {
        sprite.set(x - 1, stemHeight, kDetail);
        sprite.set(x + 2, stemHeight + 1, kDetail);
        sprite.set(x, stemHeight + 2, kDetail);
    }
}

constexpr PlantSprite mushrooms(bool spots)
{
    PlantSprite sprite;
    mushroom(sprite, 5, 5, 4, spots);
    mushroom(sprite, 10, 3, 3, spots);
    return sprite;
}

constexpr PlantSprite sugarCane()
{
    PlantSprite sprite;
    constexpr int columns[3] = { 3, 8, 12 };
    constexpr int heights[3] = { 16, 15, 12 };
    for (int stalk = 0; stalk < 3; ++stalk) {
        const int x = columns[stalk];
        for (int y = 0; y < heights[stalk]; ++y) {
            const bool node = y % 5 == 4;
            sprite.set(x, y, node ? kAccent : kBase);
            sprite.set(x + 1, y, node ? kAccent : kShade);
        }
        const int top = heights[stalk] - 1;
        sprite.set(x - 1, top - 1, kShade);
        sprite.set(x + 2, top - 2, kShade);
    }
    return sprite;
}

constexpr PlantSprite bush()
{
    PlantSprite sprite;
    std::uint32_t state = 77u;
    for (int y = 0; y < 13; ++y) {
        for (int x = 0; x < kSpriteSize; ++x) {
            const int dx = x - 8;
            const int dy = (y - 5) * 4 / 3;
            if (dx * dx + dy * dy > 40)
                continue;
            const std::uint32_t roll = nextRandom(state);
            if (roll % 6 == 0)
                continue;
            sprite.set(x, y, (roll >> 3) % 2 == 0 && y > 4 ? kShade : kBase);
        }
    }
    return sprite;
}

constexpr PlantSprite wheat(int height, bool ears)
{
    PlantSprite sprite;
    std::uint32_t state = 97u + static_cast<std::uint32_t>(height);
    for (int stalk = 0; stalk < 6; ++stalk) {
        const int x = 1 + stalk * 5 / 2 + static_cast<int>(nextRandom(state) % 2);
        const int top = height - static_cast<int>(nextRandom(state) % 3);
        for (int y = 0; y < top; ++y)
            sprite.set(x, y, y < top / 2 ? kShade : kBase);
        if (!ears) {
            sprite.set(x + 1, top - 2, kBase);
            continue;
        }
        for (int y = top - 5; y < top; ++y) {
            sprite.set(x, y, kAccent);
            sprite.set(x + (y % 2 == 0 ? 1 : -1), y, kDetail);
        }
    }
    return sprite;
}

constexpr PlantSprite sapling()
{
    PlantSprite sprite;
    std::uint32_t state = 409u;
    for (int y = 0; y < 6; ++y)
        sprite.set(7 + (y > 3 ? 1 : 0), y, kAccent);
    for (int y = 4; y < 14; ++y) {
        for (int x = 2; x < 14; ++x) {
            const int dx = x - 8;
            const int dy = y - 9;
            if (dx * dx + dy * dy > 22 || nextRandom(state) % 7 == 0)
                continue;
            sprite.set(x, y, nextRandom(state) % 3 == 0 ? kShade : kBase);
        }
    }
    return sprite;
}

constexpr PlantSprite heather()
{
    PlantSprite sprite;
    std::uint32_t state = 311u;
    constexpr int columns[3] = { 3, 7, 11 };
    constexpr int heights[3] = { 9, 12, 10 };
    for (int stalk = 0; stalk < 3; ++stalk) {
        const int x = columns[stalk];
        for (int y = 0; y < heights[stalk]; ++y)
            sprite.set(x, y, y > 4 ? kShade : kBase);
        for (int y = heights[stalk] - 4; y < heights[stalk]; ++y) {
            sprite.set(x, y, kAccent);
            sprite.set(x - 1, y, nextRandom(state) % 2 == 0 ? kAccent : kDetail);
            sprite.set(x + 1, y, nextRandom(state) % 2 == 0 ? kDetail : kAccent);
        }
        sprite.set(x, heights[stalk], kDetail);
    }
    return sprite;
}
}

inline constexpr std::array<PlantSprite, kPlantTileCount> kPlantSprites{
    detail::grassBlades(3, 5, 11u),
    detail::grassBlades(9, 7, 23u),
    detail::fern(),
    detail::flower(9, 2, detail::Bloom::Round, 1u),
    detail::flower(11, 3, detail::Bloom::Poppy, 2u),
    detail::flower(10, 2, detail::Bloom::Star, 3u),
    detail::flower(10, 3, detail::Bloom::Daisy, 4u),
    detail::flower(11, 3, detail::Bloom::Sphere, 5u),
    detail::flower(9, 3, detail::Bloom::Tulip, 6u),
    detail::deadBush(),
    detail::mushrooms(true),
    detail::mushrooms(false),
    detail::sugarCane(),
    detail::bush(),
    detail::heather(),
    detail::wheat(6, false),
    detail::wheat(11, false),
    detail::wheat(15, true),
    detail::sapling(),
};

constexpr const PlantSprite& plantSprite(BlockTile tile)
{
    return kPlantSprites[static_cast<std::size_t>(tile) - kFirstPlantTile];
}
}

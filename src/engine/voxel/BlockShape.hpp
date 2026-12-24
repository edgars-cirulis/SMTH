#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace Engine::Voxel {
enum class BlockShape : std::uint8_t {
    Cube,
    Plant,
    Slab,
    Stairs,
    Fence,
    Wall,
    Gate,
    Pane,
    Door,
    Ladder,
    Torch,
    Trapdoor,
    Carpet,
    Lantern,
    Chest,
    Sign,
    Banner,
    Beam,
    Bed,
    Farmland,
};

enum class BlockCategory : std::uint8_t {
    Natural,
    Wood,
    Stone,
    Colored,
    Shaped,
    Utility,
    Plants,
    Hidden,
};
inline constexpr std::size_t kCategoryCount = 7;

enum Facing : std::uint8_t {
    North,
    East,
    South,
    West,
};

inline constexpr std::array<int, 4> kFacingX{ 0, 1, 0, -1 };
inline constexpr std::array<int, 4> kFacingZ{ -1, 0, 1, 0 };

constexpr std::uint8_t opposite(std::uint8_t facing) noexcept
{
    return static_cast<std::uint8_t>((facing + 2) & 3);
}
constexpr std::uint8_t clockwise(std::uint8_t facing) noexcept
{
    return static_cast<std::uint8_t>((facing + 1) & 3);
}
constexpr std::uint8_t counterClockwise(std::uint8_t facing) noexcept
{
    return static_cast<std::uint8_t>((facing + 3) & 3);
}

struct Box {
    std::uint8_t x0 = 0;
    std::uint8_t y0 = 0;
    std::uint8_t z0 = 0;
    std::uint8_t x1 = 16;
    std::uint8_t y1 = 16;
    std::uint8_t z1 = 16;

    friend constexpr bool operator==(const Box&, const Box&) = default;
};

inline constexpr std::size_t kMaxBoxes = 12;

struct BoxList {
    std::array<Box, kMaxBoxes> items{};
    std::uint8_t count = 0;

    constexpr void add(int x0, int y0, int z0, int x1, int y1, int z1)
    {
        items[count++] = { static_cast<std::uint8_t>(x0), static_cast<std::uint8_t>(y0), static_cast<std::uint8_t>(z0),
                           static_cast<std::uint8_t>(x1), static_cast<std::uint8_t>(y1), static_cast<std::uint8_t>(z1) };
    }
    constexpr const Box* begin() const noexcept { return items.data(); }
    constexpr const Box* end() const noexcept { return items.data() + count; }
    constexpr bool empty() const noexcept { return count == 0; }
};

enum class BoxKind : std::uint8_t {
    Visual,
    Collision,
    Selection,
};
}

#pragma once

#include "BlockShape.hpp"
#include "Blocks.hpp"

#include <array>
#include <cstdint>

namespace Engine::Voxel {
enum class StairCorner : std::uint8_t {
    Straight,
    OuterLeft,
    OuterRight,
    InnerLeft,
    InnerRight,
};

constexpr int boxMin(const Box& box, int axis) noexcept
{
    return axis == 0 ? box.x0 : (axis == 1 ? box.y0 : box.z0);
}
constexpr int boxMax(const Box& box, int axis) noexcept
{
    return axis == 0 ? box.x1 : (axis == 1 ? box.y1 : box.z1);
}

constexpr std::uint8_t stairFacing(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}
constexpr std::uint8_t stairHalf(const BlockDefinition& definition) noexcept
{
    return static_cast<std::uint8_t>(definition.state >> 2);
}

constexpr std::uint8_t doorFacing(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}
constexpr bool doorHingeRight(const BlockDefinition& definition) noexcept
{
    return (definition.state & 4u) != 0;
}
constexpr bool doorOpen(const BlockDefinition& definition) noexcept
{
    return (definition.state & 8u) != 0;
}
constexpr bool doorUpper(const BlockDefinition& definition) noexcept
{
    return (definition.state & 16u) != 0;
}
constexpr std::uint8_t gateFacing(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}
constexpr bool gateOpen(const BlockDefinition& definition) noexcept
{
    return (definition.state & 4u) != 0;
}
constexpr std::uint8_t ladderFacing(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}

constexpr std::uint8_t trapdoorHinge(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}
constexpr bool trapdoorOpen(const BlockDefinition& definition) noexcept
{
    return (definition.state & 4u) != 0;
}
constexpr bool trapdoorTop(const BlockDefinition& definition) noexcept
{
    return (definition.state & 8u) != 0;
}
constexpr std::uint8_t wallMountFacing(const BlockDefinition& definition) noexcept
{
    return definition.state & 3u;
}
constexpr bool lanternHanging(const BlockDefinition& definition) noexcept
{
    return definition.state == 1;
}
constexpr bool beamAlongZ(const BlockDefinition& definition) noexcept
{
    return (definition.state & 1u) != 0;
}
constexpr bool beamTop(const BlockDefinition& definition) noexcept
{
    return (definition.state & 2u) != 0;
}

constexpr std::uint8_t makeTrapdoorState(std::uint8_t hinge, bool open, bool top) noexcept
{
    return static_cast<std::uint8_t>(hinge | (open ? 4 : 0) | (top ? 8 : 0));
}
constexpr std::uint8_t makeBeamState(bool alongZ, bool top) noexcept
{
    return static_cast<std::uint8_t>((alongZ ? 1 : 0) | (top ? 2 : 0));
}

constexpr std::uint8_t makeStairState(std::uint8_t facing, std::uint8_t half) noexcept
{
    return static_cast<std::uint8_t>(facing | (half << 2));
}
constexpr std::uint8_t makeDoorState(std::uint8_t facing, bool hingeRight, bool open, bool upper) noexcept
{
    return static_cast<std::uint8_t>(facing | (hingeRight ? 4 : 0) | (open ? 8 : 0) | (upper ? 16 : 0));
}
constexpr std::uint8_t makeGateState(std::uint8_t facing, bool open) noexcept
{
    return static_cast<std::uint8_t>(facing | (open ? 4 : 0));
}

constexpr bool supportsFenceLine(BlockId neighbor, std::uint8_t direction) noexcept
{
    const BlockDefinition& definition = blockDefinition(neighbor);
    if (definition.shape == BlockShape::Fence)
        return true;
    if (definition.shape == BlockShape::Gate)
        return ((gateFacing(definition) ^ direction) & 1u) != 0;
    return isSturdy(neighbor);
}

constexpr bool supportsWallLine(BlockId neighbor, std::uint8_t direction) noexcept
{
    const BlockDefinition& definition = blockDefinition(neighbor);
    if (definition.shape == BlockShape::Wall || definition.shape == BlockShape::Pane)
        return true;
    if (definition.shape == BlockShape::Gate)
        return ((gateFacing(definition) ^ direction) & 1u) != 0;
    return isSturdy(neighbor);
}

constexpr bool supportsPaneLine(BlockId neighbor) noexcept
{
    const BlockDefinition& definition = blockDefinition(neighbor);
    if (definition.shape == BlockShape::Pane || definition.shape == BlockShape::Wall)
        return true;
    if (definition.shape == BlockShape::Cube && definition.cutout && definition.solid)
        return true;
    return isSturdy(neighbor);
}

template <typename At>
constexpr StairCorner stairCorner(const BlockDefinition& definition, const At& at) noexcept
{
    const std::uint8_t facing = stairFacing(definition);
    const std::uint8_t half = stairHalf(definition);
    const auto stairAt = [&](int dx, int dz) -> const BlockDefinition* {
        const BlockDefinition& other = blockDefinition(at(dx, 0, dz));
        return other.shape == BlockShape::Stairs ? &other : nullptr;
    };
    const auto canTake = [&](std::uint8_t side) {
        const BlockDefinition* other = stairAt(kFacingX[side], kFacingZ[side]);
        return other == nullptr || stairFacing(*other) != facing || stairHalf(*other) != half;
    };
    if (const BlockDefinition* front = stairAt(kFacingX[facing], kFacingZ[facing]); front != nullptr && stairHalf(*front) == half) {
        const std::uint8_t other = stairFacing(*front);
        if (((other ^ facing) & 1u) != 0 && canTake(opposite(other)))
            return other == counterClockwise(facing) ? StairCorner::OuterLeft : StairCorner::OuterRight;
    }
    if (const BlockDefinition* back = stairAt(-kFacingX[facing], -kFacingZ[facing]); back != nullptr && stairHalf(*back) == half) {
        const std::uint8_t other = stairFacing(*back);
        if (((other ^ facing) & 1u) != 0 && canTake(other))
            return other == counterClockwise(facing) ? StairCorner::InnerLeft : StairCorner::InnerRight;
    }
    return StairCorner::Straight;
}

namespace shape_detail {
constexpr std::uint8_t towardMask(std::uint8_t facing) noexcept
{
    switch (facing) {
        case North:
            return 0b0011;
        case East:
            return 0b1010;
        case South:
            return 0b1100;
        default:
            return 0b0101;
    }
}

constexpr std::uint8_t stairStepMask(std::uint8_t facing, StairCorner corner) noexcept
{
    const std::uint8_t toward = towardMask(facing);
    const std::uint8_t left = towardMask(counterClockwise(facing));
    const std::uint8_t right = towardMask(clockwise(facing));
    const std::uint8_t back = towardMask(opposite(facing));
    switch (corner) {
        case StairCorner::OuterLeft:
            return toward & left;
        case StairCorner::OuterRight:
            return toward & right;
        case StairCorner::InnerLeft:
            return toward | (back & left);
        case StairCorner::InnerRight:
            return toward | (back & right);
        default:
            return toward;
    }
}

constexpr void addStepBoxes(BoxList& list, std::uint8_t mask, int y0, int y1) noexcept
{
    std::uint8_t used = 0;
    for (int z = 0; z < 2; ++z) {
        const std::uint8_t row = static_cast<std::uint8_t>(3u << (2 * z));
        if ((mask & row) == row) {
            list.add(0, y0, z * 8, 16, y1, z * 8 + 8);
            used |= row;
        }
    }
    for (int x = 0; x < 2; ++x) {
        const std::uint8_t column = static_cast<std::uint8_t>(0b0101u << x);
        if (((mask & ~used) & column) == column) {
            list.add(x * 8, y0, 0, x * 8 + 8, y1, 16);
            used |= column;
        }
    }
    for (int cell = 0; cell < 4; ++cell) {
        const std::uint8_t bit = static_cast<std::uint8_t>(1u << cell);
        if ((mask & ~used & bit) != 0) {
            const int x = (cell & 1) * 8;
            const int z = (cell >> 1) * 8;
            list.add(x, y0, z, x + 8, y1, z + 8);
        }
    }
}

constexpr void addStairs(BoxList& list, const BlockDefinition& definition, StairCorner corner) noexcept
{
    const std::uint8_t half = stairHalf(definition);
    if (half == 0) {
        list.add(0, 0, 0, 16, 8, 16);
        addStepBoxes(list, stairStepMask(stairFacing(definition), corner), 8, 16);
    } else {
        list.add(0, 8, 0, 16, 16, 16);
        addStepBoxes(list, stairStepMask(stairFacing(definition), corner), 0, 8);
    }
}

constexpr Box edgeBox(std::uint8_t edge, int thickness) noexcept
{
    switch (edge) {
        case North:
            return { 0, 0, 0, 16, 16, static_cast<std::uint8_t>(thickness) };
        case East:
            return { static_cast<std::uint8_t>(16 - thickness), 0, 0, 16, 16, 16 };
        case South:
            return { 0, 0, static_cast<std::uint8_t>(16 - thickness), 16, 16, 16 };
        default:
            return { 0, 0, 0, static_cast<std::uint8_t>(thickness), 16, 16 };
    }
}

constexpr void addDoor(BoxList& list, const BlockDefinition& definition) noexcept
{
    const std::uint8_t facing = doorFacing(definition);
    std::uint8_t edge = opposite(facing);
    if (doorOpen(definition))
        edge = doorHingeRight(definition) ? opposite(counterClockwise(facing)) : opposite(clockwise(facing));
    const Box box = edgeBox(edge, 3);
    list.add(box.x0, box.y0, box.z0, box.x1, box.y1, box.z1);
}

constexpr void addGate(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    const bool alongX = (gateFacing(definition) & 1u) == 0;
    const bool open = gateOpen(definition);
    if (kind == BoxKind::Collision) {
        if (!open) {
            if (alongX)
                list.add(0, 0, 6, 16, 24, 10);
            else
                list.add(6, 0, 0, 10, 24, 16);
        }
        return;
    }
    if (alongX) {
        list.add(0, 5, 7, 2, 16, 9);
        list.add(14, 5, 7, 16, 16, 9);
        if (!open) {
            list.add(2, 6, 7, 14, 9, 9);
            list.add(2, 12, 7, 14, 15, 9);
            list.add(6, 9, 7, 10, 12, 9);
        } else {
            list.add(0, 6, 9, 2, 9, 15);
            list.add(14, 6, 9, 16, 9, 15);
            list.add(0, 12, 9, 2, 15, 15);
            list.add(14, 12, 9, 16, 15, 15);
        }
    } else {
        list.add(7, 5, 0, 9, 16, 2);
        list.add(7, 5, 14, 9, 16, 16);
        if (!open) {
            list.add(7, 6, 2, 9, 9, 14);
            list.add(7, 12, 2, 9, 15, 14);
            list.add(7, 9, 6, 9, 12, 10);
        } else {
            list.add(9, 6, 0, 15, 9, 2);
            list.add(9, 6, 14, 15, 9, 16);
            list.add(9, 12, 0, 15, 15, 2);
            list.add(9, 12, 14, 15, 15, 16);
        }
    }
}

constexpr void addLadder(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    const int thickness = kind == BoxKind::Visual ? 1 : 3;
    const Box box = edgeBox(opposite(ladderFacing(definition)), thickness);
    list.add(box.x0, box.y0, box.z0, box.x1, box.y1, box.z1);
}

constexpr Box turnBox(const Box& box, std::uint8_t quarterTurns) noexcept
{
    Box result = box;
    for (std::uint8_t turn = 0; turn < quarterTurns; ++turn) {
        const Box before = result;
        result.x0 = static_cast<std::uint8_t>(16 - before.z1);
        result.x1 = static_cast<std::uint8_t>(16 - before.z0);
        result.z0 = before.x0;
        result.z1 = before.x1;
    }
    return result;
}

constexpr void addTurned(BoxList& list, std::uint8_t facing, int x0, int y0, int z0, int x1, int y1, int z1) noexcept
{
    const Box box = turnBox({ static_cast<std::uint8_t>(x0), static_cast<std::uint8_t>(y0), static_cast<std::uint8_t>(z0),
                              static_cast<std::uint8_t>(x1), static_cast<std::uint8_t>(y1), static_cast<std::uint8_t>(z1) },
                            facing);
    list.add(box.x0, box.y0, box.z0, box.x1, box.y1, box.z1);
}

constexpr void addTrapdoor(BoxList& list, const BlockDefinition& definition) noexcept
{
    if (trapdoorOpen(definition)) {
        const Box box = edgeBox(trapdoorHinge(definition), 3);
        list.add(box.x0, box.y0, box.z0, box.x1, box.y1, box.z1);
    } else if (trapdoorTop(definition)) {
        list.add(0, 13, 0, 16, 16, 16);
    } else {
        list.add(0, 0, 0, 16, 3, 16);
    }
}

constexpr void addLantern(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    if (kind == BoxKind::Collision)
        return;
    if (lanternHanging(definition)) {
        list.add(5, 3, 5, 11, 11, 11);
        list.add(6, 11, 6, 10, 13, 10);
        list.add(7, 13, 7, 9, 16, 9);
    } else {
        list.add(5, 0, 5, 11, 8, 11);
        list.add(6, 8, 6, 10, 10, 10);
        list.add(7, 10, 7, 9, 12, 9);
    }
}

constexpr void addSign(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    if (kind == BoxKind::Collision)
        return;
    addTurned(list, wallMountFacing(definition), 1, 6, 14, 15, 14, 16);
}

constexpr void addBanner(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    if (kind == BoxKind::Collision)
        return;
    const std::uint8_t facing = wallMountFacing(definition);
    addTurned(list, facing, 1, 14, 13, 15, 16, 16);
    addTurned(list, facing, 2, 0, 15, 14, 14, 16);
}

constexpr void addBeam(BoxList& list, const BlockDefinition& definition) noexcept
{
    const int y0 = beamTop(definition) ? 10 : 0;
    if (beamAlongZ(definition))
        list.add(5, y0, 0, 11, y0 + 6, 16);
    else
        list.add(0, y0, 5, 16, y0 + 6, 11);
}

constexpr void addTorch(BoxList& list, const BlockDefinition& definition, BoxKind kind) noexcept
{
    if (kind == BoxKind::Collision)
        return;
    if (definition.state == 0) {
        list.add(7, 0, 7, 9, 10, 9);
        return;
    }
    const std::uint8_t facing = static_cast<std::uint8_t>(definition.state - 1);
    switch (facing) {
        case North:
            list.add(7, 3, 11, 9, 13, 13);
            list.add(7, 5, 13, 9, 7, 16);
            break;
        case East:
            list.add(3, 3, 7, 5, 13, 9);
            list.add(0, 5, 7, 3, 7, 9);
            break;
        case South:
            list.add(7, 3, 3, 9, 13, 5);
            list.add(7, 5, 0, 9, 7, 3);
            break;
        default:
            list.add(11, 3, 7, 13, 13, 9);
            list.add(13, 5, 7, 16, 7, 9);
            break;
    }
}
}

template <typename At>
constexpr BoxList shapeBoxes(BlockId id, BoxKind kind, const At& at) noexcept
{
    BoxList list;
    const BlockDefinition& definition = blockDefinition(id);
    switch (definition.shape) {
        case BlockShape::Cube:
            if (id != Air && !isWater(id))
                list.add(0, 0, 0, 16, 16, 16);
            break;
        case BlockShape::Plant:
            if (kind == BoxKind::Selection)
                list.add(0, 0, 0, 16, 16, 16);
            break;
        case BlockShape::Slab:
            if (definition.state == 0)
                list.add(0, 0, 0, 16, 8, 16);
            else
                list.add(0, 8, 0, 16, 16, 16);
            break;
        case BlockShape::Stairs:
            shape_detail::addStairs(list, definition, stairCorner(definition, at));
            break;
        case BlockShape::Fence: {
            list.add(6, 0, 6, 10, kind == BoxKind::Collision ? 24 : 16, 10);
            for (std::uint8_t direction = 0; direction < 4; ++direction) {
                if (!supportsFenceLine(at(kFacingX[direction], 0, kFacingZ[direction]), direction))
                    continue;
                const int lo = 0;
                const int hi = 16;
                const bool collision = kind == BoxKind::Collision;
                const int y0 = collision ? 0 : 6;
                const int y1 = collision ? 24 : 15;
                switch (direction) {
                    case North:
                        if (kind == BoxKind::Visual) {
                            list.add(7, 6, lo, 9, 9, 6);
                            list.add(7, 12, lo, 9, 15, 6);
                        } else {
                            list.add(7, y0, lo, 9, y1, 6);
                        }
                        break;
                    case East:
                        if (kind == BoxKind::Visual) {
                            list.add(10, 6, 7, hi, 9, 9);
                            list.add(10, 12, 7, hi, 15, 9);
                        } else {
                            list.add(10, y0, 7, hi, y1, 9);
                        }
                        break;
                    case South:
                        if (kind == BoxKind::Visual) {
                            list.add(7, 6, 10, 9, 9, hi);
                            list.add(7, 12, 10, 9, 15, hi);
                        } else {
                            list.add(7, y0, 10, 9, y1, hi);
                        }
                        break;
                    default:
                        if (kind == BoxKind::Visual) {
                            list.add(lo, 6, 7, 6, 9, 9);
                            list.add(lo, 12, 7, 6, 15, 9);
                        } else {
                            list.add(lo, y0, 7, 6, y1, 9);
                        }
                        break;
                }
            }
            break;
        }
        case BlockShape::Wall: {
            const int top = kind == BoxKind::Collision ? 24 : 16;
            const int armTop = kind == BoxKind::Collision ? 24 : 14;
            list.add(4, 0, 4, 12, top, 12);
            for (std::uint8_t direction = 0; direction < 4; ++direction) {
                if (!supportsWallLine(at(kFacingX[direction], 0, kFacingZ[direction]), direction))
                    continue;
                switch (direction) {
                    case North:
                        list.add(5, 0, 0, 11, armTop, 4);
                        break;
                    case East:
                        list.add(12, 0, 5, 16, armTop, 11);
                        break;
                    case South:
                        list.add(5, 0, 12, 11, armTop, 16);
                        break;
                    default:
                        list.add(0, 0, 5, 4, armTop, 11);
                        break;
                }
            }
            break;
        }
        case BlockShape::Pane: {
            list.add(7, 0, 7, 9, 16, 9);
            std::array<bool, 4> connected{};
            bool any = false;
            for (std::uint8_t direction = 0; direction < 4; ++direction) {
                connected[direction] = supportsPaneLine(at(kFacingX[direction], 0, kFacingZ[direction]));
                any = any || connected[direction];
            }
            for (std::uint8_t direction = 0; direction < 4; ++direction) {
                if (!connected[direction] && any)
                    continue;
                switch (direction) {
                    case North:
                        list.add(7, 0, 0, 9, 16, 7);
                        break;
                    case East:
                        list.add(9, 0, 7, 16, 16, 9);
                        break;
                    case South:
                        list.add(7, 0, 9, 9, 16, 16);
                        break;
                    default:
                        list.add(0, 0, 7, 7, 16, 9);
                        break;
                }
            }
            break;
        }
        case BlockShape::Door:
            shape_detail::addDoor(list, definition);
            break;
        case BlockShape::Gate:
            shape_detail::addGate(list, definition, kind);
            break;
        case BlockShape::Ladder:
            shape_detail::addLadder(list, definition, kind);
            break;
        case BlockShape::Torch:
            shape_detail::addTorch(list, definition, kind);
            break;
        case BlockShape::Trapdoor:
            shape_detail::addTrapdoor(list, definition);
            break;
        case BlockShape::Carpet:
            list.add(0, 0, 0, 16, 1, 16);
            break;
        case BlockShape::Lantern:
            shape_detail::addLantern(list, definition, kind);
            break;
        case BlockShape::Chest:
            list.add(1, 0, 1, 15, 14, 15);
            break;
        case BlockShape::Bed:
            if (kind == BoxKind::Visual) {
                list.add(0, 3, 0, 16, 9, 16);
                list.add(1, 0, 1, 4, 3, 4);
                list.add(12, 0, 1, 15, 3, 4);
                list.add(1, 0, 12, 4, 3, 15);
                list.add(12, 0, 12, 15, 3, 15);
            } else {
                list.add(0, 0, 0, 16, 9, 16);
            }
            break;
        case BlockShape::Farmland:
            list.add(0, 0, 0, 16, 15, 16);
            break;
        case BlockShape::Sign:
            shape_detail::addSign(list, definition, kind);
            break;
        case BlockShape::Banner:
            shape_detail::addBanner(list, definition, kind);
            break;
        case BlockShape::Beam:
            shape_detail::addBeam(list, definition);
            break;
    }
    return list;
}

constexpr BoxList shapeBoxes(BlockId id, BoxKind kind) noexcept
{
    return shapeBoxes(id, kind, [](int, int, int) { return Air; });
}

constexpr bool faceCoveredBy(const Box& box, int axis, int sign, const BoxList& neighbor) noexcept
{
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    const int plane = sign > 0 ? boxMax(box, axis) : boxMin(box, axis);
    if (plane != (sign > 0 ? 16 : 0))
        return false;
    for (const Box& other : neighbor) {
        if (sign > 0 ? boxMin(other, axis) != 0 : boxMax(other, axis) != 16)
            continue;
        if (boxMin(other, u) <= boxMin(box, u) && boxMax(other, u) >= boxMax(box, u) && boxMin(other, v) <= boxMin(box, v) &&
            boxMax(other, v) >= boxMax(box, v))
            return true;
    }
    return false;
}

constexpr bool sameBoxFaceHidden(const Box& box, int axis, int sign, const BoxList& boxes) noexcept
{
    const int u = (axis + 1) % 3;
    const int v = (axis + 2) % 3;
    const int plane = sign > 0 ? boxMax(box, axis) : boxMin(box, axis);
    for (const Box& other : boxes) {
        if (&other == &box)
            continue;
        const int facing = sign > 0 ? boxMin(other, axis) : boxMax(other, axis);
        if (facing != plane)
            continue;
        if (boxMin(other, u) <= boxMin(box, u) && boxMax(other, u) >= boxMax(box, u) && boxMin(other, v) <= boxMin(box, v) &&
            boxMax(other, v) >= boxMax(box, v))
            return true;
    }
    return false;
}

constexpr Box boundsOf(const BoxList& list) noexcept
{
    Box result{ 16, 16, 16, 0, 0, 0 };
    for (const Box& box : list) {
        result.x0 = box.x0 < result.x0 ? box.x0 : result.x0;
        result.y0 = box.y0 < result.y0 ? box.y0 : result.y0;
        result.z0 = box.z0 < result.z0 ? box.z0 : result.z0;
        result.x1 = box.x1 > result.x1 ? box.x1 : result.x1;
        result.y1 = box.y1 > result.y1 ? box.y1 : result.y1;
        result.z1 = box.z1 > result.z1 ? box.z1 : result.z1;
    }
    return result;
}
}

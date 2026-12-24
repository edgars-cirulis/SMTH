#pragma once

#include "BlockShapes.hpp"
#include "Blocks.hpp"
#include "VoxelTypes.hpp"

#include <array>
#include <cmath>
#include <optional>
#include <vector>

namespace Engine::Voxel {
struct PlacementResult {
    std::array<PlacedBlock, 2> blocks{};
    int count = 0;

    void add(Int3 cell, BlockId id) { blocks[static_cast<std::size_t>(count++)] = { cell, id }; }
    const PlacedBlock* begin() const noexcept { return blocks.data(); }
    const PlacedBlock* end() const noexcept { return blocks.data() + count; }
};

struct PlacementRequest {
    BlockId item = Air;
    Int3 target;
    Int3 normal;
    std::array<double, 3> point{};
    float yaw = 0.0f;
};

constexpr std::uint8_t facingFromYaw(float yaw) noexcept
{
    const float x = std::cos(yaw);
    const float z = std::sin(yaw);
    if (std::abs(x) > std::abs(z))
        return x > 0.0f ? East : West;
    return z > 0.0f ? South : North;
}

constexpr std::optional<std::uint8_t> facingFromNormal(Int3 normal) noexcept
{
    if (normal.y != 0)
        return std::nullopt;
    if (normal.x == 1 && normal.z == 0)
        return East;
    if (normal.x == -1 && normal.z == 0)
        return West;
    if (normal.z == 1 && normal.x == 0)
        return South;
    if (normal.z == -1 && normal.x == 0)
        return North;
    return std::nullopt;
}

constexpr Int3 offsetOf(Int3 cell, std::uint8_t facing, int distance = 1) noexcept
{
    return { cell.x + kFacingX[facing] * distance, cell.y, cell.z + kFacingZ[facing] * distance };
}

template <typename Get>
bool blockSupportsTop(BlockId id, const Get&) noexcept
{
    const BlockDefinition& definition = blockDefinition(id);
    if (isSturdy(id))
        return true;
    return definition.shape == BlockShape::Slab && definition.state == 1;
}

template <typename Get>
bool blockSupportsBottom(BlockId id, const Get&) noexcept
{
    const BlockDefinition& definition = blockDefinition(id);
    if (isSturdy(id))
        return true;
    switch (definition.shape) {
        case BlockShape::Slab:
            return definition.state == 1;
        case BlockShape::Beam:
            return beamTop(definition);
        case BlockShape::Fence:
        case BlockShape::Wall:
            return true;
        default:
            return false;
    }
}

template <typename Get>
bool isCellFree(BlockId id, const Get&) noexcept
{
    return isOpenCell(id) || isWater(id);
}

template <typename Get>
std::optional<PlacementResult> planPlacement(const PlacementRequest& request, const Get& get)
{
    const BlockDefinition& item = blockDefinition(request.item);
    const BlockId aimed = get(request.target.x, request.target.y, request.target.z);
    const BlockDefinition& aimedDefinition = blockDefinition(aimed);
    PlacementResult result;

    if (item.shape == BlockShape::Slab && aimedDefinition.shape == BlockShape::Slab && itemOf(aimed) == request.item &&
        aimedDefinition.full != 0) {
        const bool fromAbove = request.normal.y == 1 && aimedDefinition.state == 0;
        const bool fromBelow = request.normal.y == -1 && aimedDefinition.state == 1;
        if (fromAbove || fromBelow) {
            result.add(request.target, aimedDefinition.full);
            return result;
        }
    }

    const bool replacesPlant = isPlant(aimed);
    Int3 cell = request.target;
    if (!replacesPlant) {
        if (request.normal == Int3{})
            return std::nullopt;
        cell = { request.target.x + request.normal.x, request.target.y + request.normal.y, request.target.z + request.normal.z };
    }
    if (!isCellFree(get(cell.x, cell.y, cell.z), get))
        return std::nullopt;

    const Int3 below{ cell.x, cell.y - 1, cell.z };
    const bool upperHalf = request.normal.y == -1 || (request.normal.y == 0 && (request.point[1] - std::floor(request.point[1])) > 0.5);
    const auto place = [&](BlockId id) {
        result.add(cell, id);
        return result;
    };

    switch (item.shape) {
        case BlockShape::Cube:
            return place(item.faced ? withState(request.item, opposite(facingFromYaw(request.yaw))) : request.item);
        case BlockShape::Plant:
            if (!canSupportPlant(get(below.x, below.y, below.z)))
                return std::nullopt;
            return place(request.item);
        case BlockShape::Slab:
            return place(withState(request.item, upperHalf ? 1 : 0));
        case BlockShape::Stairs:
            return place(withState(request.item, makeStairState(facingFromYaw(request.yaw), upperHalf ? 1 : 0)));
        case BlockShape::Fence:
        case BlockShape::Wall:
        case BlockShape::Pane:
            return place(request.item);
        case BlockShape::Gate:
            return place(withState(request.item, makeGateState(facingFromYaw(request.yaw), false)));
        case BlockShape::Door: {
            const Int3 above{ cell.x, cell.y + 1, cell.z };
            if (above.y > WorldMaxY || !isCellFree(get(above.x, above.y, above.z), get) || !isSturdy(get(below.x, below.y, below.z)))
                return std::nullopt;
            const std::uint8_t facing = facingFromYaw(request.yaw);
            const std::uint8_t sideways = clockwise(facing);
            double lateral = (request.point[0] - cell.x) * kFacingX[sideways] + (request.point[2] - cell.z) * kFacingZ[sideways];
            lateral = kFacingX[sideways] + kFacingZ[sideways] > 0 ? lateral : 1.0 + lateral;
            const bool hingeRight = lateral > 0.5;
            result.add(cell, withState(request.item, makeDoorState(facing, hingeRight, false, false)));
            result.add(above, withState(request.item, makeDoorState(facing, hingeRight, false, true)));
            return result;
        }
        case BlockShape::Ladder: {
            const std::optional<std::uint8_t> facing = facingFromNormal(request.normal);
            if (!facing || replacesPlant)
                return std::nullopt;
            if (!isSturdy(aimed))
                return std::nullopt;
            return place(withState(request.item, *facing));
        }
        case BlockShape::Torch: {
            if (replacesPlant)
                return std::nullopt;
            if (request.normal.y == 1) {
                if (!blockSupportsTop(aimed, get))
                    return std::nullopt;
                return place(request.item);
            }
            const std::optional<std::uint8_t> facing = facingFromNormal(request.normal);
            if (!facing || !isSturdy(aimed))
                return std::nullopt;
            return place(withState(request.item, static_cast<std::uint8_t>(1 + *facing)));
        }
        case BlockShape::Trapdoor: {
            const std::optional<std::uint8_t> side = replacesPlant ? std::nullopt : facingFromNormal(request.normal);
            const std::uint8_t hinge = side ? opposite(*side) : facingFromYaw(request.yaw);
            const bool top = side ? upperHalf : request.normal.y == -1;
            return place(withState(request.item, makeTrapdoorState(hinge, false, top)));
        }
        case BlockShape::Carpet:
            if (!blockSupportsTop(get(below.x, below.y, below.z), get))
                return std::nullopt;
            return place(request.item);
        case BlockShape::Lantern: {
            const Int3 above{ cell.x, cell.y + 1, cell.z };
            const bool canStand = blockSupportsTop(get(below.x, below.y, below.z), get);
            const bool canHang = blockSupportsBottom(get(above.x, above.y, above.z), get);
            const bool hang = request.normal.y == -1 || (request.normal.y == 0 && !canStand && canHang);
            if (hang ? !canHang : !canStand)
                return std::nullopt;
            return place(withState(request.item, hang ? 1 : 0));
        }
        case BlockShape::Chest:
        case BlockShape::Farmland:
            return place(request.item);
        case BlockShape::Bed: {
            const std::uint8_t facing = facingFromYaw(request.yaw);
            const Int3 head = offsetOf(cell, facing);
            const Int3 underHead{ head.x, head.y - 1, head.z };
            if (!isCellFree(get(head.x, head.y, head.z), get) || !blockSupportsTop(get(below.x, below.y, below.z), get) ||
                !blockSupportsTop(get(underHead.x, underHead.y, underHead.z), get))
                return std::nullopt;
            result.add(cell, withState(request.item, facing));
            result.add(head, withState(request.item, static_cast<std::uint8_t>(facing | 4u)));
            return result;
        }
        case BlockShape::Sign:
        case BlockShape::Banner: {
            const std::optional<std::uint8_t> facing = replacesPlant ? std::nullopt : facingFromNormal(request.normal);
            if (!facing || !isSturdy(aimed))
                return std::nullopt;
            return place(withState(request.item, *facing));
        }
        case BlockShape::Beam: {
            const std::uint8_t facing = facingFromYaw(request.yaw);
            return place(withState(request.item, makeBeamState((facing & 1u) == 0, upperHalf)));
        }
    }
    return std::nullopt;
}

template <typename Get>
std::vector<PlacedBlock> toggleInteractive(Int3 cell, const Get& get)
{
    std::vector<PlacedBlock> changes;
    const BlockId id = get(cell.x, cell.y, cell.z);
    const BlockDefinition& definition = blockDefinition(id);
    if (definition.shape == BlockShape::Gate) {
        changes.push_back({ cell, withState(definition.item, static_cast<std::uint8_t>(definition.state ^ 4u)) });
    } else if (definition.shape == BlockShape::Trapdoor) {
        changes.push_back({ cell, withState(definition.item, static_cast<std::uint8_t>(definition.state ^ 4u)) });
    } else if (definition.shape == BlockShape::Door) {
        const bool upper = doorUpper(definition);
        const Int3 partner{ cell.x, cell.y + (upper ? -1 : 1), cell.z };
        const BlockId other = get(partner.x, partner.y, partner.z);
        changes.push_back({ cell, withState(definition.item, static_cast<std::uint8_t>(definition.state ^ 8u)) });
        const BlockDefinition& otherDefinition = blockDefinition(other);
        if (otherDefinition.shape == BlockShape::Door && otherDefinition.item == definition.item)
            changes.push_back({ partner, withState(definition.item, static_cast<std::uint8_t>(otherDefinition.state ^ 8u)) });
    }
    return changes;
}

constexpr bool isInteractive(BlockId id) noexcept
{
    const BlockShape shape = blockDefinition(id).shape;
    return shape == BlockShape::Door || shape == BlockShape::Gate || shape == BlockShape::Trapdoor;
}

constexpr bool dependsOnSupport(BlockId id) noexcept
{
    const BlockShape shape = blockDefinition(id).shape;
    return shape == BlockShape::Door || shape == BlockShape::Ladder || shape == BlockShape::Torch || shape == BlockShape::Carpet ||
           shape == BlockShape::Lantern || shape == BlockShape::Sign || shape == BlockShape::Banner || shape == BlockShape::Bed;
}

template <typename Get>
bool lostSupport(Int3 cell, const Get& get)
{
    const BlockId id = get(cell.x, cell.y, cell.z);
    const BlockDefinition& definition = blockDefinition(id);
    switch (definition.shape) {
        case BlockShape::Torch: {
            if (definition.state == 0)
                return !blockSupportsTop(get(cell.x, cell.y - 1, cell.z), get);
            const Int3 wall = offsetOf(cell, opposite(static_cast<std::uint8_t>(definition.state - 1)));
            return !isSturdy(get(wall.x, wall.y, wall.z));
        }
        case BlockShape::Ladder: {
            const Int3 wall = offsetOf(cell, opposite(ladderFacing(definition)));
            return !isSturdy(get(wall.x, wall.y, wall.z));
        }
        case BlockShape::Door: {
            const bool upper = doorUpper(definition);
            const BlockDefinition& partner = blockDefinition(get(cell.x, cell.y + (upper ? -1 : 1), cell.z));
            if (partner.shape != BlockShape::Door || partner.item != definition.item || doorUpper(partner) == upper)
                return true;
            return !upper && !isSturdy(get(cell.x, cell.y - 1, cell.z));
        }
        case BlockShape::Bed: {
            const bool head = (definition.state & 4u) != 0;
            const auto facing = static_cast<std::uint8_t>(definition.state & 3u);
            const Int3 other = offsetOf(cell, head ? opposite(facing) : facing);
            const BlockDefinition& partner = blockDefinition(get(other.x, other.y, other.z));
            return partner.shape != BlockShape::Bed || partner.state != (definition.state ^ 4u);
        }
        case BlockShape::Carpet:
            return !blockSupportsTop(get(cell.x, cell.y - 1, cell.z), get);
        case BlockShape::Lantern:
            if (lanternHanging(definition))
                return !blockSupportsBottom(get(cell.x, cell.y + 1, cell.z), get);
            return !blockSupportsTop(get(cell.x, cell.y - 1, cell.z), get);
        case BlockShape::Sign:
        case BlockShape::Banner: {
            const Int3 wall = offsetOf(cell, opposite(wallMountFacing(definition)));
            return !isSturdy(get(wall.x, wall.y, wall.z));
        }
        default:
            return false;
    }
}

template <typename Get>
std::vector<Int3> unsupportedAround(Int3 changed, const Get& get, const std::vector<Int3>& alreadyRemoved)
{
    std::vector<Int3> removed = alreadyRemoved;
    const auto view = [&](int x, int y, int z) {
        for (const Int3& cell : removed)
            if (cell.x == x && cell.y == y && cell.z == z)
                return Air;
        return get(x, y, z);
    };
    std::vector<Int3> pending{ changed };
    constexpr std::array<Int3, 7> offsets{
        { { 0, 0, 0 }, { 1, 0, 0 }, { -1, 0, 0 }, { 0, 1, 0 }, { 0, -1, 0 }, { 0, 0, 1 }, { 0, 0, -1 } }
    };
    while (!pending.empty()) {
        const Int3 center = pending.back();
        pending.pop_back();
        for (const Int3& offset : offsets) {
            const Int3 cell{ center.x + offset.x, center.y + offset.y, center.z + offset.z };
            if (!dependsOnSupport(view(cell.x, cell.y, cell.z)) || !lostSupport(cell, view))
                continue;
            removed.push_back(cell);
            pending.push_back(cell);
        }
    }
    removed.erase(removed.begin(), removed.begin() + static_cast<std::ptrdiff_t>(alreadyRemoved.size()));
    return removed;
}
}

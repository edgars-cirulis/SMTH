#include "Inventory.hpp"

#include <algorithm>
#include <utility>

namespace Game {
std::uint8_t mergeInto(ItemStack& target, ItemStack& source, std::uint8_t most) noexcept
{
    if (source.empty() || (!target.empty() && !sameKind(target, source)))
        return 0;
    const std::uint8_t held = target.empty() ? std::uint8_t{ 0 } : target.count;
    const int room = maxStackOf(source.id) - held;
    const int moved = std::min({ room, static_cast<int>(source.count), static_cast<int>(most) });
    if (moved <= 0)
        return 0;
    if (target.empty())
        target = { source.id, 0, source.wear };
    target.count = static_cast<std::uint8_t>(target.count + moved);
    source.count = static_cast<std::uint8_t>(source.count - moved);
    if (source.count == 0)
        source = {};
    return static_cast<std::uint8_t>(moved);
}

void clickSlot(ItemStack& slot, ItemStack& held, bool secondary) noexcept
{
    if (held.empty()) {
        if (slot.empty())
            return;
        if (!secondary) {
            std::swap(slot, held);
            return;
        }
        const auto half = static_cast<std::uint8_t>((slot.count + 1) / 2);
        held = { slot.id, half, slot.wear };
        slot.count = static_cast<std::uint8_t>(slot.count - half);
        if (slot.count == 0)
            slot = {};
        return;
    }
    if (slot.empty() || sameKind(slot, held)) {
        mergeInto(slot, held, secondary ? 1 : 255);
        return;
    }
    if (!secondary)
        std::swap(slot, held);
}

std::uint8_t Inventory::add(ItemStack stack) noexcept
{
    if (stack.empty())
        return 0;
    const std::uint8_t before = stack.count;
    if (!slots[selected].empty())
        mergeInto(slots[selected], stack);
    for (ItemStack& slot : slots)
        if (!slot.empty())
            mergeInto(slot, stack);
    for (ItemStack& slot : slots)
        if (slot.empty())
            mergeInto(slot, stack);
    return static_cast<std::uint8_t>(before - stack.count);
}

bool Inventory::hasRoomFor(const ItemStack& stack) const noexcept
{
    int room = 0;
    for (const ItemStack& slot : slots) {
        if (slot.empty())
            room += maxStackOf(stack.id);
        else if (sameKind(slot, stack))
            room += maxStackOf(stack.id) - slot.count;
    }
    return room >= stack.count;
}

int Inventory::count(const std::function<bool(ItemId)>& wanted) const
{
    int total = 0;
    for (const ItemStack& slot : slots)
        if (!slot.empty() && wanted(slot.id))
            total += slot.count;
    return total;
}

bool Inventory::take(const std::function<bool(ItemId)>& wanted, int amount)
{
    if (count(wanted) < amount)
        return false;
    for (std::size_t i = slots.size(); i-- > 0 && amount > 0;) {
        ItemStack& slot = slots[i];
        if (slot.empty() || !wanted(slot.id))
            continue;
        const int taken = std::min(amount, static_cast<int>(slot.count));
        slot.count = static_cast<std::uint8_t>(slot.count - taken);
        amount -= taken;
        if (slot.count == 0)
            slot = {};
    }
    return true;
}

bool wearItem(ItemStack& stack, int amount) noexcept
{
    const std::uint16_t limit = stack.empty() ? std::uint16_t{ 0 } : itemDefinition(stack.id).durability;
    if (limit == 0 || amount <= 0)
        return false;
    const int worn = stack.wear + amount;
    if (worn >= limit) {
        stack = {};
        return true;
    }
    stack.wear = static_cast<std::uint16_t>(worn);
    return false;
}

bool Inventory::wearHand(int amount) noexcept
{
    return wearItem(slots[selected], amount);
}

int Inventory::protection() const noexcept
{
    int total = 0;
    for (const ItemStack& piece : armor)
        if (!piece.empty())
            total += itemDefinition(piece.id).protection;
    return total;
}

void Inventory::wearArmor(int amount) noexcept
{
    for (ItemStack& piece : armor)
        wearItem(piece, amount);
}

void Inventory::clear() noexcept
{
    slots.fill({});
    armor.fill({});
}
}

#pragma once

#include "Items.hpp"

#include <array>
#include <cstddef>
#include <functional>
#include <span>

namespace Game {
inline constexpr std::size_t kHotbarSize = 9;
inline constexpr std::size_t kPackSize = 36;

std::uint8_t mergeInto(ItemStack& target, ItemStack& source, std::uint8_t most = 255) noexcept;
void clickSlot(ItemStack& slot, ItemStack& held, bool secondary) noexcept;

class Inventory {
   public:
    std::array<ItemStack, kPackSize> slots{};
    std::array<ItemStack, kArmorSlots> armor{};
    ItemStack offhand;
    std::size_t selected = 0;

    ItemStack& hand() noexcept { return slots[selected]; }
    const ItemStack& hand() const noexcept { return slots[selected]; }

    std::uint8_t add(ItemStack stack) noexcept;
    bool hasRoomFor(const ItemStack& stack) const noexcept;
    int count(const std::function<bool(ItemId)>& wanted) const;
    bool take(const std::function<bool(ItemId)>& wanted, int amount);
    bool wearHand(int amount = 1) noexcept;
    int protection() const noexcept;
    void wearArmor(int amount) noexcept;
    void clear() noexcept;

    friend bool operator==(const Inventory&, const Inventory&) = default;
};

bool wearItem(ItemStack& stack, int amount) noexcept;
}

#pragma once

#include "game/items/Items.hpp"

#include <cstdint>
#include <vector>

namespace Game {
struct Toughness {
    float hardness = 1.0f;
    ToolKind tool = ToolKind::None;
    std::uint8_t tier = 0;
    bool needsTool = false;
    bool unbreakable = false;
};

Toughness toughnessOf(Engine::Voxel::BlockId id);

struct MiningConditions {
    ItemId held = kNoItem;
    bool underwater = false;
    bool grounded = true;
};

bool harvests(const Toughness& toughness, ItemId held);
float secondsToBreak(Engine::Voxel::BlockId id, const MiningConditions& conditions);

struct Loot {
    std::vector<ItemStack> items;
    int experience = 0;
};
Loot lootOf(Engine::Voxel::BlockId id, ItemId held, std::uint32_t roll);

Engine::Voxel::BlockId strippedLog(Engine::Voxel::BlockId id);
}

#pragma once

#include "engine/voxel/VoxelTypes.hpp"
#include "engine/voxel/VoxelWorld.hpp"
#include "game/items/Items.hpp"

#include <array>
#include <cstdint>
#include <functional>
#include <span>
#include <string>
#include <unordered_map>
#include <vector>

namespace Game {
inline constexpr std::size_t kChestSlots = 27;

struct Chest {
    std::array<ItemStack, kChestSlots> slots{};
};

struct Furnace {
    ItemStack input;
    ItemStack fuel;
    ItemStack output;
    float burning = 0.0f;
    float burnTotal = 0.0f;
    float cooked = 0.0f;
    float experience = 0.0f;

    bool lit() const noexcept { return burning > 0.0f; }
    bool idle() const noexcept { return burning <= 0.0f && input.empty() && fuel.empty() && output.empty(); }
};

enum class Treasure : std::uint8_t { Village, Crypt };

class Containers {
   public:
    using Cell = Engine::Voxel::Int3;

    Chest& chestAt(Cell cell, const std::function<Chest()>& found);
    bool hasChest(Cell cell) const { return chests.contains(cell); }
    void placeChest(Cell cell) { chests.try_emplace(cell); }
    Furnace& furnaceAt(Cell cell) { return furnaces[cell]; }
    std::vector<ItemStack> empty(Cell cell);
    void plant(Cell cell, float seconds) { growing[cell] = seconds; }

    struct Changes {
        std::vector<std::pair<Cell, bool>> furnaces;
        std::vector<Cell> ripened;
    };
    Changes tick(float seconds, const std::function<bool(Cell)>& loaded);

    std::string save() const;
    void load(const std::string& text);

   private:
    std::unordered_map<Cell, Chest, Engine::Voxel::Int3Hash> chests;
    std::unordered_map<Cell, Furnace, Engine::Voxel::Int3Hash> furnaces;
    std::unordered_map<Cell, float, Engine::Voxel::Int3Hash> growing;
};

Chest treasure(Treasure kind, std::uint64_t seed);
bool stepFurnace(Furnace& furnace, float seconds);
std::vector<Engine::Voxel::PlacedBlock> growTree(Engine::Voxel::Int3 base, std::uint32_t roll, Engine::Voxel::BlockView& blocks);
}

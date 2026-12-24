#pragma once

#include "game/items/Inventory.hpp"
#include "game/survival/Vitals.hpp"

#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <string>
#include <vector>

namespace Game {
enum class GameMode : std::uint8_t { Survival, Creative };
enum class WorldKind : std::uint8_t { Normal, Islands, Highlands };

inline constexpr std::array<std::string_view, 2> kModeNames{ "survival", "creative" };
inline constexpr std::array<std::string_view, 4> kDifficultyNames{ "peaceful", "easy", "normal", "hard" };
inline constexpr std::array<std::string_view, 3> kWorldKindNames{ "normal", "islands", "highlands" };

struct WorldRules {
    std::string name = "New World";
    std::string seedText;
    GameMode mode = GameMode::Survival;
    Difficulty difficulty = Difficulty::Normal;
    WorldKind kind = WorldKind::Normal;
    bool hardcore = false;
    bool villages = true;
    bool caves = true;
    bool commands = false;
    bool keepInventory = false;
    bool monsters = true;
    bool animals = true;
    bool weather = true;
    bool daylightCycle = true;
    bool starterKit = false;
    bool waystones = true;
    int dayMinutes = 20;

    friend bool operator==(const WorldRules&, const WorldRules&) = default;
};

struct Statistics {
    double playSeconds = 0.0;
    std::int64_t blocksMined = 0;
    std::int64_t blocksPlaced = 0;
    std::int64_t monstersSlain = 0;
    std::int64_t itemsCrafted = 0;
    std::int64_t deaths = 0;
    double distance = 0.0;
    friend bool operator==(const Statistics&, const Statistics&) = default;
};

struct SavedGame {
    WorldRules rules;
    VitalsState vitals;
    Inventory inventory;
    std::optional<glm::dvec3> home;
    bool wardenDefeated = false;
    int day = 1;
    std::vector<std::string> goals;
    Statistics statistics;
};

std::string encodeGame(const SavedGame& game);
SavedGame decodeGame(const std::string& text);

std::string encodeStack(const ItemStack& stack);
ItemStack decodeStack(std::string_view text);
std::string encodeStacks(std::span<const ItemStack> stacks);
void decodeStacks(std::string_view text, std::span<ItemStack> stacks);

std::uint32_t seedFromText(std::string_view text);
std::string randomSeedText();
int seaLevelOf(WorldKind kind) noexcept;
}

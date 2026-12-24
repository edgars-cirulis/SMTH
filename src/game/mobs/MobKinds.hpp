#pragma once

#include "engine/voxel/Biomes.hpp"
#include "game/items/Items.hpp"
#include "game/survival/Vitals.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <string_view>
#include <vector>

namespace Game {
enum class MobKind : std::uint8_t { Cow, Pig, Sheep, Chicken, Deer, Wolf, Zombie, Skeleton, Spider, Warden };
inline constexpr std::size_t kMobKinds = 10;

enum class Voice : std::uint8_t { Idle, Hurt, Death, Attack };

struct MobTraits {
    std::string_view key;
    std::string_view name;
    float health = 10.0f;
    double halfWidth = 0.4;
    double height = 1.2;
    float walkSpeed = 1.4f;
    float runSpeed = 4.2f;
    float damage = 0.0f;
    float attackSeconds = 1.0f;
    float reach = 1.4f;
    float sight = 16.0f;
    int experience = 2;
    bool hostile = false;
    bool burns = false;
    ItemId food = kNoItem;
    Harm harm = Harm::Zombie;
};

const MobTraits& traitsOf(MobKind kind) noexcept;
std::optional<MobKind> findMob(std::string_view key);
std::vector<ItemStack> mobLoot(MobKind kind, std::uint32_t roll, bool charred);
std::vector<MobKind> animalsOf(Engine::Voxel::Biome biome);
}

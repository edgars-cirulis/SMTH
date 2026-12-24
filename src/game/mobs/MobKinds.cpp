#include "MobKinds.hpp"

#include <algorithm>

namespace Game {
namespace {
constexpr std::array<MobTraits, kMobKinds> kTraits{ {
    { .key = "cow",
      .name = "Cow",
      .health = 10,
      .halfWidth = 0.45,
      .height = 1.4,
      .walkSpeed = 1.2f,
      .runSpeed = 3.6f,
      .food = Items::WheatGrain },
    { .key = "pig",
      .name = "Pig",
      .health = 10,
      .halfWidth = 0.42,
      .height = 0.9,
      .walkSpeed = 1.3f,
      .runSpeed = 3.8f,
      .food = Items::Apple },
    { .key = "sheep",
      .name = "Sheep",
      .health = 8,
      .halfWidth = 0.43,
      .height = 1.25,
      .walkSpeed = 1.2f,
      .runSpeed = 3.6f,
      .food = Items::WheatGrain },
    { .key = "chicken",
      .name = "Chicken",
      .health = 4,
      .halfWidth = 0.22,
      .height = 0.7,
      .walkSpeed = 1.1f,
      .runSpeed = 3.4f,
      .food = Items::Seeds },
    { .key = "deer",
      .name = "Deer",
      .health = 10,
      .halfWidth = 0.42,
      .height = 1.6,
      .walkSpeed = 1.5f,
      .runSpeed = 6.4f,
      .food = Items::Berries },
    { .key = "wolf",
      .name = "Wolf",
      .health = 14,
      .halfWidth = 0.34,
      .height = 0.9,
      .walkSpeed = 1.7f,
      .runSpeed = 5.6f,
      .damage = 4.0f,
      .attackSeconds = 0.9f,
      .reach = 1.5f,
      .sight = 18.0f,
      .food = Items::Bone,
      .harm = Harm::Wolf },
    { .key = "zombie",
      .name = "Zombie",
      .health = 20,
      .halfWidth = 0.3,
      .height = 1.85,
      .walkSpeed = 1.0f,
      .runSpeed = 3.0f,
      .damage = 3.5f,
      .attackSeconds = 1.1f,
      .reach = 1.5f,
      .sight = 24.0f,
      .experience = 5,
      .hostile = true,
      .burns = true,
      .harm = Harm::Zombie },
    { .key = "skeleton",
      .name = "Skeleton",
      .health = 18,
      .halfWidth = 0.28,
      .height = 1.85,
      .walkSpeed = 1.2f,
      .runSpeed = 3.1f,
      .damage = 3.5f,
      .attackSeconds = 2.0f,
      .reach = 14.0f,
      .sight = 20.0f,
      .experience = 6,
      .hostile = true,
      .burns = true,
      .harm = Harm::Skeleton },
    { .key = "spider",
      .name = "Spider",
      .health = 16,
      .halfWidth = 0.6,
      .height = 0.8,
      .walkSpeed = 1.5f,
      .runSpeed = 4.0f,
      .damage = 3.0f,
      .attackSeconds = 1.0f,
      .reach = 1.6f,
      .sight = 18.0f,
      .experience = 5,
      .hostile = true,
      .harm = Harm::Spider },
    { .key = "warden",
      .name = "Crypt Warden",
      .health = 160,
      .halfWidth = 0.7,
      .height = 2.9,
      .walkSpeed = 1.2f,
      .runSpeed = 3.4f,
      .damage = 9.0f,
      .attackSeconds = 1.8f,
      .reach = 2.6f,
      .sight = 22.0f,
      .experience = 120,
      .hostile = true,
      .harm = Harm::Warden },
} };
}

const MobTraits& traitsOf(MobKind kind) noexcept
{
    return kTraits[static_cast<std::size_t>(kind)];
}

std::optional<MobKind> findMob(std::string_view key)
{
    const auto found = std::find_if(kTraits.begin(), kTraits.end(), [&](const MobTraits& traits) { return traits.key == key; });
    return found == kTraits.end() ? std::nullopt : std::optional(static_cast<MobKind>(found - kTraits.begin()));
}

std::vector<ItemStack> mobLoot(MobKind kind, std::uint32_t roll, bool charred)
{
    using namespace Items;
    std::vector<ItemStack> loot;
    loot.reserve(4);
    std::uint32_t state = roll * 0x9e3779b1u + 0x1234567u;
    const auto between = [&state](int low, int high) {
        state ^= state << 13;
        state ^= state >> 17;
        state ^= state << 5;
        return low + static_cast<int>(state % static_cast<std::uint32_t>(high - low + 1));
    };
    const auto drop = [&loot](ItemId item, int count) {
        if (count > 0)
            loot.push_back({ item, static_cast<std::uint8_t>(count), 0 });
    };
    switch (kind) {
        case MobKind::Cow:
            drop(charred ? CookedBeef : RawBeef, between(1, 3));
            drop(Leather, between(1, 2));
            break;
        case MobKind::Pig:
            drop(charred ? CookedPork : RawPork, between(1, 3));
            break;
        case MobKind::Sheep:
            drop(charred ? CookedMutton : RawMutton, between(1, 2));
            drop(Engine::Voxel::Blocks::WhiteWool, between(1, 2));
            break;
        case MobKind::Chicken:
            drop(charred ? CookedChicken : RawChicken, 1);
            drop(Feather, between(1, 3));
            break;
        case MobKind::Deer:
            drop(charred ? CookedVenison : RawVenison, between(1, 3));
            drop(Leather, between(0, 2));
            break;
        case MobKind::Wolf:
            drop(Bone, between(0, 1));
            break;
        case MobKind::Zombie:
            drop(RottenFlesh, between(0, 2));
            if (between(0, 24) == 0)
                drop(IronIngot, 1);
            break;
        case MobKind::Skeleton:
            drop(Bone, between(0, 2));
            drop(Arrow, between(0, 3));
            if (between(0, 14) == 0)
                loot.push_back({ Bow, 1, static_cast<std::uint16_t>(between(120, 230)) });
            break;
        case MobKind::Spider:
            drop(String, between(1, 3));
            break;
        case MobKind::Warden:
            drop(WardenHeart, 1);
            drop(AetherShard, between(6, 10));
            drop(Diamond, between(2, 4));
            drop(RecallCrystal, 2);
            break;
    }
    return loot;
}

std::vector<MobKind> animalsOf(Engine::Voxel::Biome biome)
{
    using Engine::Voxel::Biome;
    using enum MobKind;
    switch (biome) {
        case Biome::Plains:
        case Biome::Meadow:
        case Biome::CherryGrove:
            return { Cow, Sheep, Sheep, Pig, Chicken, Deer };
        case Biome::Forest:
        case Biome::BirchForest:
        case Biome::DarkForest:
            return { Deer, Pig, Chicken, Wolf, Cow };
        case Biome::Taiga:
        case Biome::SnowyTaiga:
        case Biome::Grove:
            return { Wolf, Deer, Deer, Sheep };
        case Biome::SnowyPlains:
            return { Sheep, Wolf, Deer };
        case Biome::Savanna:
            return { Cow, Sheep, Chicken };
        case Biome::Jungle:
        case Biome::Swamp:
            return { Chicken, Pig };
        case Biome::WindsweptHills:
            return { Sheep, Sheep, Deer };
        default:
            return {};
    }
}
}

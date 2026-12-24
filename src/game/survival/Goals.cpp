#include "Goals.hpp"

#include <algorithm>
#include <array>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;

constexpr int of(MobKind kind)
{
    return static_cast<int>(kind);
}

const std::array<Goal, 35>& table()
{
    static const std::array<Goal, 35> all{ {
        { "timber", "Timber", "Hold the left button on a tree until a log drops.", Blocks::Wood, Feat::GotLog, 0, 4 },
        { "workbench", "A Place to Work", "Open the pack with E and craft a crafting table from four planks.", Blocks::CraftingTable,
          Feat::Got, Blocks::CraftingTable, 4 },
        { "first_pick", "First Pickaxe", "Craft a wooden pickaxe at the crafting table.", Items::WoodPickaxe, Feat::Got, Items::WoodPickaxe,
          5 },
        { "waystone", "The Stones Remember", "Follow the bright mark on the compass to the standing stones and touch the glowing one.",
          Items::RecallCrystal, Feat::Waystone, 0, 12 },
        { "stone_age", "Stone Age", "Mine cobblestone and craft a stone pickaxe.", Items::StonePickaxe, Feat::Got, Items::StonePickaxe, 6 },
        { "light", "Hold Back the Dark", "Make torches from coal and sticks. Monsters avoid the light.", Blocks::Torch, Feat::Got,
          Blocks::Torch, 6 },
        { "furnace", "Fire It Up", "Build a furnace from eight cobblestone.", Blocks::Furnace, Feat::Got, Blocks::Furnace, 6 },
        { "warm_meal", "A Warm Meal", "Cook meat in a furnace and eat it.", Items::CookedBeef, Feat::Ate, 1, 8 },
        { "first_night", "Still Standing", "Live through the first night.", Blocks::OakDoor, Feat::Day, 2, 15 },
        { "bed", "Sweet Dreams", "Craft a bed from wool and planks and sleep in it.", Blocks::Bed, Feat::Slept, 0, 10 },
        { "skilled", "Practice Pays", "Raise any skill to level 3. Press K to see them.", Items::IronSword, Feat::Skilled, 3, 10 },
        { "rift", "Stitching the Sky", "When a rift opens, stand your ground until it closes.", Items::AetherShard, Feat::RiftClosed, 0,
          25 },
        { "iron", "Iron Will", "Smelt raw iron into an ingot.", Items::IronIngot, Feat::Got, Items::IronIngot, 12 },
        { "iron_pick", "Sharper Tools", "Craft an iron pickaxe.", Items::IronPickaxe, Feat::Got, Items::IronPickaxe, 12 },
        { "armor", "Suit Up", "Wear a full set of armor.", Items::IronChestplate, Feat::Armored, 0, 20 },
        { "zombie", "Back to the Grave", "Defeat a zombie.", Items::IronSword, Feat::Slew, of(MobKind::Zombie), 8 },
        { "skeleton", "Bone Collector", "Defeat a skeleton.", Items::Bone, Feat::Slew, of(MobKind::Skeleton), 10 },
        { "spider", "Web Cutter", "Defeat a spider.", Items::String, Feat::Slew, of(MobKind::Spider), 10 },
        { "parry", "Perfect Timing", "Raise your guard with the right button just before a blow lands.", Items::IronShield, Feat::Parried,
          0, 12 },
        { "wander", "Wanderer", "Discover five regions.", Items::LeatherBoots, Feat::Wandered, 5, 15 },
        { "bow", "Straight Shooter", "Craft or find a bow.", Items::Bow, Feat::Got, Items::Bow, 10 },
        { "harvest", "Green Thumb", "Till soil with a hoe, plant seeds and harvest ripe wheat.", Items::WheatGrain, Feat::Harvested, 0,
          12 },
        { "herd", "Good Shepherd", "Feed two animals of one kind so they have a young one.", Items::WheatGrain, Feat::Bred, 0, 12 },
        { "friend", "Best Friend", "Win over a wolf with bones.", Items::Bone, Feat::Tamed, 0, 15 },
        { "village", "New Neighbours", "Find a village.", Blocks::Chest, Feat::Village, 0, 15 },
        { "champion", "Giant's Fall", "Defeat a champion. They glow, and they leap.", Items::IronGreatsword, Feat::Champion, 0, 25 },
        { "deep", "Into the Deep", "Dig down below height -20.", Blocks::Deepslate, Feat::Deep, 0, 15 },
        { "high", "On Top of the World", "Climb above height 130.", Blocks::Snow, Feat::High, 0, 15 },
        { "diamond", "Shine Bright", "Mine a diamond with an iron pickaxe.", Items::Diamond, Feat::Got, Items::Diamond, 25 },
        { "aether", "Strange Glow", "Find an aether shard deep below or in a crypt.", Items::AetherShard, Feat::Got, Items::AetherShard,
          20 },
        { "recall", "There and Back Again", "Use a recall crystal to return home.", Items::RecallCrystal, Feat::Recalled, 0, 15 },
        { "crypt", "Cold Stones", "Enter the crypt near where you arrived.", Blocks::Moss, Feat::Crypt, 0, 20 },
        { "warden", "Crypt Breaker", "Defeat the Crypt Warden.", Items::WardenHeart, Feat::Slew, of(MobKind::Warden), 60 },
        { "masterwork", "Master at Work", "Craft a masterwork.", Items::DiamondSword, Feat::Masterwork, 0, 40 },
        { "week", "One Week Later", "Survive until day eight.", Items::GoldenApple, Feat::Day, 8, 50 },
    } };
    return all;
}
}

std::span<const Goal> goals()
{
    return table();
}

bool Journal::done(const Goal& goal) const
{
    return std::find(finished.begin(), finished.end(), goal.id) != finished.end();
}

std::vector<const Goal*> Journal::note(Feat feat, int subject)
{
    std::vector<const Goal*> reached;
    for (const Goal& goal : goals()) {
        const bool matches =
            goal.feat == feat &&
            (feat == Feat::Day || feat == Feat::Skilled || feat == Feat::Wandered ? subject >= goal.subject : subject == goal.subject);
        if (!matches || done(goal))
            continue;
        finished.emplace_back(goal.id);
        reached.push_back(&goal);
    }
    return reached;
}

const Goal* Journal::next() const
{
    for (const Goal& goal : goals())
        if (!done(goal) && (stones || goal.feat != Feat::Waystone))
            return &goal;
    return nullptr;
}

void Journal::restore(const std::vector<std::string>& ids)
{
    finished.clear();
    for (const Goal& goal : goals())
        if (std::find(ids.begin(), ids.end(), goal.id) != ids.end())
            finished.emplace_back(goal.id);
}
}

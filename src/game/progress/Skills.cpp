#include "Skills.hpp"

#include "game/world/Record.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
const std::array<SkillInfo, kSkills>& skillTable()
{
    static const std::array<SkillInfo, kSkills> table{ {
        { "blades", "Blades", "Fight with swords, daggers, axes and greatswords", "+2% melee damage", Items::IronSword, 0xe8695a },
        { "archery", "Archery", "Hit creatures with arrows and aether bolts", "+2% ranged damage", Items::Bow, 0xe7b85c },
        { "guard", "Guard", "Block, parry and dodge attacks", "-1% damage taken", Items::IronShield, 0x6fa8e8 },
        { "mining", "Mining", "Break stone and ore with a pickaxe", "+2% mining speed", Items::IronPickaxe, 0x9fb0be },
        { "woodcraft", "Woodcraft", "Fell trees and work wood", "+2% chopping speed", Items::IronAxe, 0xb98a55 },
        { "farming", "Farming", "Harvest crops and raise animals", "Crops ripen 1% sooner", Items::WheatGrain, 0x9ccf5a },
        { "crafting", "Crafting", "Make tools, weapons and armor", "Better odds of fine work", Engine::Voxel::Blocks::CraftingTable,
          0xd59a4c },
        { "exploration", "Exploration", "Discover regions, waystones and secrets", "-1% stamina for sprinting", Items::RecallCrystal,
          0x62d0ea },
    } };
    return table;
}

constexpr std::array<Perk, kBoons> kPerkTable{ {
    { Boon::Finisher, Skill::Blades, 3, "finisher", "Finisher", "The third strike of a combo hits 30% harder." },
    { Boon::Executioner, Skill::Blades, 7, "executioner", "Executioner", "+35% damage to foes below a third of their health." },
    { Boon::WideArc, Skill::Blades, 7, "wide_arc", "Wide Arc", "Charged strikes hit every foe in front of you." },
    { Boon::SecondWind, Skill::Blades, 12, "second_wind", "Second Wind", "Defeating a foe gives back 35 stamina." },
    { Boon::QuickDraw, Skill::Archery, 3, "quick_draw", "Quick Draw", "Bows draw 25% faster." },
    { Boon::Fletcher, Skill::Archery, 7, "fletcher", "Fletcher", "Half of the arrows that hit return to you." },
    { Boon::HeavyDraw, Skill::Archery, 7, "heavy_draw", "Heavy Draw", "+30% damage from a full draw." },
    { Boon::TwinShot, Skill::Archery, 12, "twin_shot", "Twin Shot", "A full draw looses a second arrow for free." },
    { Boon::FirmStance, Skill::Guard, 3, "firm_stance", "Firm Stance", "Blocking costs 30% less stamina." },
    { Boon::LongParry, Skill::Guard, 7, "long_parry", "Long Parry", "The moment to parry lasts 60% longer." },
    { Boon::QuickStep, Skill::Guard, 7, "quick_step", "Quick Step", "Dodging costs 40% less stamina." },
    { Boon::Riposte, Skill::Guard, 12, "riposte", "Riposte", "Your first strike after a parry deals double damage." },
    { Boon::KeenEye, Skill::Mining, 3, "keen_eye", "Keen Eye", "Ore gives an extra piece a quarter of the time." },
    { Boon::Prospector, Skill::Mining, 7, "prospector", "Prospector", "Ore gives an extra piece half of the time." },
    { Boon::Stonebreaker, Skill::Mining, 7, "stonebreaker", "Stonebreaker", "Pickaxes work 25% faster." },
    { Boon::VeinSense, Skill::Mining, 12, "vein_sense", "Vein Sense", "Breaking ore brings down the vein around it." },
    { Boon::CleanCuts, Skill::Woodcraft, 3, "clean_cuts", "Clean Cuts", "Axes chop 25% faster." },
    { Boon::Timber, Skill::Woodcraft, 7, "timber", "Timber", "Cutting a trunk brings down the logs above it." },
    { Boon::Carpenter, Skill::Woodcraft, 7, "carpenter", "Carpenter", "A fifth of the wooden blocks you place cost nothing." },
    { Boon::Cleaver, Skill::Woodcraft, 12, "cleaver", "Cleaver", "Axes deal 30% more damage in a fight." },
    { Boon::FullBaskets, Skill::Farming, 3, "full_baskets", "Full Baskets", "Every harvest gives one more wheat." },
    { Boon::HeartyMeals, Skill::Farming, 7, "hearty_meals", "Hearty Meals", "Food also restores 10 health." },
    { Boon::GreenHands, Skill::Farming, 7, "green_hands", "Green Hands", "Crops you plant ripen a third sooner." },
    { Boon::Shepherd, Skill::Farming, 12, "shepherd", "Shepherd", "Animals you bring together have twins." },
    { Boon::CarefulWork, Skill::Crafting, 3, "careful_work", "Careful Work", "Fine and superior work turn up more often." },
    { Boon::Thrifty, Skill::Crafting, 7, "thrifty", "Thrifty", "A fifth of the time one ingredient comes back." },
    { Boon::FineTuning, Skill::Crafting, 7, "fine_tuning", "Fine Tuning", "What you craft is never plain common work." },
    { Boon::MasterTouch, Skill::Crafting, 12, "master_touch", "Master's Touch", "You can create masterwork gear." },
    { Boon::LightFeet, Skill::Exploration, 3, "light_feet", "Light Feet", "Sprinting costs 30% less stamina." },
    { Boon::SoftLanding, Skill::Exploration, 7, "soft_landing", "Soft Landing", "Falls hurt 40% less." },
    { Boon::DeepBreath, Skill::Exploration, 7, "deep_breath", "Deep Breath", "You can stay under water twice as long." },
    { Boon::FarTraveller, Skill::Exploration, 12, "far_traveller", "Far Traveller", "Travel by waystone is free from anywhere." },
} };

constexpr bool perkTableOrdered()
{
    for (std::size_t i = 0; i < kPerkTable.size(); ++i)
        if (static_cast<std::size_t>(kPerkTable[i].boon) != i)
            return false;
    return true;
}
static_assert(perkTableOrdered(), "Every boon needs its perk at the same place.");
}

const SkillInfo& skillInfo(Skill skill) noexcept
{
    return skillTable()[static_cast<std::size_t>(skill)];
}

std::span<const Perk> perks() noexcept
{
    return kPerkTable;
}

SkillProgress progressOf(int points) noexcept
{
    SkillProgress progress;
    int left = std::max(points, 0);
    for (;;) {
        progress.needed = 20 + 15 * progress.level + 3 * progress.level * progress.level;
        if (progress.level == kMostSkillLevel) {
            progress.into = progress.needed;
            return progress;
        }
        if (left < progress.needed) {
            progress.into = left;
            return progress;
        }
        left -= progress.needed;
        ++progress.level;
    }
}

Skills::Gain Skills::practise(Skill skill, float amount)
{
    if (!(amount > 0.0f))
        return { 0, level(skill) };
    const int before = level(skill);
    points[index(skill)] = std::min(points[index(skill)] + amount, 1.0e6f);
    const int after = level(skill);
    return { after - before, after };
}

bool Skills::has(Boon boon) const noexcept
{
    const Perk& perk = kPerkTable[static_cast<std::size_t>(boon)];
    if (level(perk.skill) < perk.level)
        return false;
    return perk.level != kPerkLevels[1] || chosen[static_cast<std::size_t>(boon)];
}

bool Skills::waiting(const Perk& perk) const noexcept
{
    if (perk.level != kPerkLevels[1] || level(perk.skill) < perk.level)
        return false;
    return std::none_of(kPerkTable.begin(), kPerkTable.end(), [&](const Perk& other) {
        return other.skill == perk.skill && other.level == perk.level && chosen[static_cast<std::size_t>(other.boon)];
    });
}

bool Skills::choose(Boon boon)
{
    if (!waiting(kPerkTable[static_cast<std::size_t>(boon)]))
        return false;
    chosen[static_cast<std::size_t>(boon)] = true;
    return true;
}

int Skills::choicesWaiting() const noexcept
{
    return static_cast<int>(std::count_if(kPerkTable.begin(), kPerkTable.end(), [this](const Perk& perk) { return waiting(perk); })) / 2;
}

std::vector<const Perk*> Skills::unlockedAt(Skill skill, int wanted) const
{
    std::vector<const Perk*> found;
    for (const Perk& perk : kPerkTable)
        if (perk.skill == skill && perk.level == wanted)
            found.push_back(&perk);
    return found;
}

float Skills::meleeDamage() const noexcept
{
    return 1.0f + 0.02f * static_cast<float>(level(Skill::Blades));
}

float Skills::arrowDamage() const noexcept
{
    return 1.0f + 0.02f * static_cast<float>(level(Skill::Archery));
}

float Skills::damageTaken() const noexcept
{
    return 1.0f - 0.01f * static_cast<float>(level(Skill::Guard));
}

float Skills::miningSpeed() const noexcept
{
    return (1.0f + 0.02f * static_cast<float>(level(Skill::Mining))) * (has(Boon::Stonebreaker) ? 1.25f : 1.0f);
}

float Skills::choppingSpeed() const noexcept
{
    return (1.0f + 0.02f * static_cast<float>(level(Skill::Woodcraft))) * (has(Boon::CleanCuts) ? 1.25f : 1.0f);
}

std::string Skills::save() const
{
    Record record;
    for (std::size_t i = 0; i < kSkills; ++i)
        record.set(skillInfo(static_cast<Skill>(i)).key, points[i]);
    std::string names;
    for (const Perk& perk : kPerkTable)
        if (chosen[static_cast<std::size_t>(perk.boon)])
            names += (names.empty() ? "" : ",") + std::string(perk.key);
    record.set("chosen", names);
    return record.text();
}

void Skills::load(std::string_view text)
{
    *this = Skills{};
    const Record record = Record::parse(text);
    for (std::size_t i = 0; i < kSkills; ++i) {
        const float value = record.get(skillInfo(static_cast<Skill>(i)).key, 0.0f);
        points[i] = std::isfinite(value) ? std::clamp(value, 0.0f, 1.0e6f) : 0.0f;
    }
    const std::string names = record.get("chosen", "");
    for (const std::string_view name : splitText(names, ','))
        for (const Perk& perk : kPerkTable)
            if (perk.key == name)
                choose(perk.boon);
}

Quality rollQuality(const Skills& skills, float roll) noexcept
{
    const auto level = static_cast<float>(skills.level(Skill::Crafting));
    const float care = skills.has(Boon::CarefulWork) ? 1.5f : 1.0f;
    const float master = skills.has(Boon::MasterTouch) ? 0.04f + 0.004f * level : 0.0f;
    const float superior = master + (0.02f + 0.012f * level) * care;
    const float fine = superior + (0.12f + 0.022f * level) * care;
    if (roll < master)
        return Quality::Masterwork;
    if (roll < superior)
        return Quality::Superior;
    return roll < fine || skills.has(Boon::FineTuning) ? Quality::Fine : Quality::Common;
}
}

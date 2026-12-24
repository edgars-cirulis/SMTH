#pragma once

#include "game/items/Items.hpp"

#include <array>
#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Game {
enum class Skill : std::uint8_t { Blades, Archery, Guard, Mining, Woodcraft, Farming, Crafting, Exploration };
inline constexpr std::size_t kSkills = 8;

enum class Boon : std::uint8_t {
    Finisher,
    Executioner,
    WideArc,
    SecondWind,
    QuickDraw,
    Fletcher,
    HeavyDraw,
    TwinShot,
    FirmStance,
    LongParry,
    QuickStep,
    Riposte,
    KeenEye,
    Prospector,
    Stonebreaker,
    VeinSense,
    CleanCuts,
    Timber,
    Carpenter,
    Cleaver,
    FullBaskets,
    HeartyMeals,
    GreenHands,
    Shepherd,
    CarefulWork,
    Thrifty,
    FineTuning,
    MasterTouch,
    LightFeet,
    SoftLanding,
    DeepBreath,
    FarTraveller,
};
inline constexpr std::size_t kBoons = 32;

struct SkillInfo {
    std::string_view key;
    std::string_view name;
    std::string_view trains;
    std::string_view everyLevel;
    ItemId icon;
    std::uint32_t color;
};

struct Perk {
    Boon boon;
    Skill skill;
    int level;
    std::string_view key;
    std::string_view name;
    std::string_view text;
};

struct SkillProgress {
    int level = 0;
    int into = 0;
    int needed = 1;

    float share() const noexcept { return static_cast<float>(into) / static_cast<float>(needed); }
};

inline constexpr int kMostSkillLevel = 20;
inline constexpr std::array<int, 3> kPerkLevels{ 3, 7, 12 };

const SkillInfo& skillInfo(Skill skill) noexcept;
std::span<const Perk> perks() noexcept;
SkillProgress progressOf(int points) noexcept;

class Skills {
   public:
    struct Gain {
        int levels = 0;
        int level = 0;
    };

    Gain practise(Skill skill, float amount);
    SkillProgress progress(Skill skill) const noexcept { return progressOf(static_cast<int>(points[index(skill)])); }
    int level(Skill skill) const noexcept { return progress(skill).level; }

    bool has(Boon boon) const noexcept;
    bool waiting(const Perk& perk) const noexcept;
    bool choose(Boon boon);
    int choicesWaiting() const noexcept;
    std::vector<const Perk*> unlockedAt(Skill skill, int level) const;

    float meleeDamage() const noexcept;
    float arrowDamage() const noexcept;
    float damageTaken() const noexcept;
    float miningSpeed() const noexcept;
    float choppingSpeed() const noexcept;

    std::string save() const;
    void load(std::string_view text);

   private:
    static constexpr std::size_t index(Skill skill) noexcept { return static_cast<std::size_t>(skill); }

    std::array<float, kSkills> points{};
    std::array<bool, kBoons> chosen{};
};

Quality rollQuality(const Skills& skills, float roll) noexcept;
}

#pragma once

#include "game/items/Items.hpp"

#include <cstdint>

namespace Game {
enum class Difficulty : std::uint8_t { Peaceful, Easy, Normal, Hard };

enum class Harm : std::uint8_t { Fall, Drowning, Hunger, Lava, Cactus, Void, Zombie, Skeleton, Spider, Wolf, Warden, Command };

struct Effort {
    float walked = 0.0f;
    float sprinted = 0.0f;
    float swum = 0.0f;
    int jumps = 0;
    bool sprintJump = false;
};

struct VitalsState {
    float health = 20.0f;
    float hunger = 20.0f;
    float saturation = 5.0f;
    float exhaustion = 0.0f;
    float air = 1.0f;
    std::int32_t experience = 0;
    std::int32_t bonusHealth = 0;
    friend bool operator==(const VitalsState&, const VitalsState&) = default;
};

struct LevelProgress {
    int level = 0;
    float fraction = 0.0f;
    int intoLevel = 0;
    int needed = 0;
};
LevelProgress levelOf(std::int32_t experience) noexcept;

class Vitals {
   public:
    static constexpr float kBaseHealth = 20.0f;
    static constexpr float kFullHunger = 20.0f;
    static constexpr float kBreathSeconds = 15.0f;

    VitalsState state;

    float maxHealth() const noexcept;
    bool dead() const noexcept { return state.health <= 0.0f; }
    bool canSprint() const noexcept { return state.hunger > 6.0f; }
    bool canEat(const ItemDefinition& food) const noexcept;
    void eat(const ItemDefinition& food) noexcept;
    void exert(float amount) noexcept { state.exhaustion += amount; }
    void exert(const Effort& effort) noexcept;

    float hurt(float amount, int protection, Harm cause) noexcept;
    void heal(float amount) noexcept;
    void gainExperience(int amount) noexcept;
    void respawn(bool keepExperience) noexcept;

    struct Surroundings {
        bool breathing = true;
        bool touchingLava = false;
        bool touchingCactus = false;
        Difficulty difficulty = Difficulty::Normal;
    };
    struct Upkeep {
        float damage = 0.0f;
        Harm cause = Harm::Hunger;
        bool gasped = false;
    };
    Upkeep tick(float seconds, const Surroundings& around) noexcept;

    Harm lastHarm() const noexcept { return cause; }

   private:
    float grace = 0.0f;
    float regenClock = 0.0f;
    float starveClock = 0.0f;
    float drownClock = 0.0f;
    float burnClock = 0.0f;
    float lastDamage = 0.0f;
    Harm cause = Harm::Command;
};

float fallDamage(float blocksFallen) noexcept;
}

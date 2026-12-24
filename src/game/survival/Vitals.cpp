#include "Vitals.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
constexpr float kGraceSeconds = 0.5f;
constexpr float kExhaustionStep = 4.0f;
constexpr float kFastRegenSeconds = 0.8f;
constexpr float kSlowRegenSeconds = 4.0f;
constexpr float kStarveSeconds = 4.0f;
constexpr float kDrownSeconds = 1.0f;
constexpr float kContactSeconds = 0.5f;
constexpr float kSafeFall = 3.0f;
constexpr int kLevelsPerHeart = 5;
constexpr int kMostExtraHearts = 10;
}

LevelProgress levelOf(std::int32_t experience) noexcept
{
    LevelProgress progress;
    int remaining = std::max(experience, 0);
    for (;;) {
        const int needed = 8 + 5 * progress.level;
        if (remaining < needed) {
            progress.needed = needed;
            progress.intoLevel = remaining;
            progress.fraction = static_cast<float>(remaining) / static_cast<float>(needed);
            return progress;
        }
        remaining -= needed;
        ++progress.level;
    }
}

float Vitals::maxHealth() const noexcept
{
    const int hearts = std::min(levelOf(state.experience).level / kLevelsPerHeart, kMostExtraHearts);
    return kBaseHealth + 2.0f * static_cast<float>(hearts) + static_cast<float>(state.bonusHealth);
}

bool Vitals::canEat(const ItemDefinition& food) const noexcept
{
    return food.hunger > 0 && (state.hunger < kFullHunger || food.look == ItemLook::Apple);
}

void Vitals::eat(const ItemDefinition& food) noexcept
{
    state.hunger = std::min(kFullHunger, state.hunger + static_cast<float>(food.hunger));
    state.saturation = std::min(state.hunger, state.saturation + food.saturation);
}

void Vitals::exert(const Effort& effort) noexcept
{
    exert(0.010f * effort.walked + 0.085f * effort.sprinted + 0.015f * effort.swum +
          static_cast<float>(effort.jumps) * (effort.sprintJump ? 0.18f : 0.05f));
}

float Vitals::hurt(float amount, int protection, Harm harm) noexcept
{
    if (dead() || amount <= 0.0f)
        return 0.0f;
    const bool armorHelps = harm == Harm::Zombie || harm == Harm::Skeleton || harm == Harm::Spider || harm == Harm::Wolf ||
                            harm == Harm::Warden || harm == Harm::Cactus;
    if (armorHelps)
        amount *= 1.0f - 0.04f * static_cast<float>(std::clamp(protection, 0, 20));
    if (grace > 0.0f && harm != Harm::Command && harm != Harm::Void) {
        if (amount <= lastDamage)
            return 0.0f;
        const float extra = amount - lastDamage;
        lastDamage = amount;
        amount = extra;
    } else {
        lastDamage = amount;
        grace = kGraceSeconds;
    }
    state.health = std::max(0.0f, state.health - amount);
    state.exhaustion += 0.1f;
    cause = harm;
    return amount;
}

void Vitals::heal(float amount) noexcept
{
    if (!dead())
        state.health = std::min(maxHealth(), state.health + amount);
}

void Vitals::gainExperience(int amount) noexcept
{
    state.experience = std::max(0, state.experience + amount);
    state.health = std::min(state.health, maxHealth());
}

void Vitals::respawn(bool keepExperience) noexcept
{
    const std::int32_t kept = keepExperience ? state.experience : state.experience * 2 / 3;
    const std::int32_t bonus = state.bonusHealth;
    *this = Vitals{};
    state.experience = kept;
    state.bonusHealth = bonus;
    state.health = maxHealth();
}

Vitals::Upkeep Vitals::tick(float seconds, const Surroundings& around) noexcept
{
    Upkeep result;
    if (dead())
        return result;
    grace = std::max(0.0f, grace - seconds);

    while (state.exhaustion >= kExhaustionStep) {
        state.exhaustion -= kExhaustionStep;
        if (state.saturation > 0.0f)
            state.saturation = std::max(0.0f, state.saturation - 1.0f);
        else if (around.difficulty != Difficulty::Peaceful)
            state.hunger = std::max(0.0f, state.hunger - 1.0f);
    }
    if (around.difficulty == Difficulty::Peaceful) {
        state.hunger = std::min(kFullHunger, state.hunger + seconds);
        state.health = std::min(maxHealth(), state.health + seconds);
    }

    const bool wellFed = state.hunger >= kFullHunger && state.saturation > 0.0f;
    const bool fed = state.hunger >= 18.0f;
    if ((wellFed || fed) && state.health < maxHealth()) {
        regenClock += seconds;
        const float interval = wellFed ? kFastRegenSeconds : kSlowRegenSeconds;
        if (regenClock >= interval) {
            regenClock = 0.0f;
            heal(1.0f);
            state.exhaustion += wellFed ? 4.0f : 6.0f;
        }
    } else {
        regenClock = 0.0f;
    }

    const auto demand = [&](float damage, Harm harm) {
        if (damage > result.damage) {
            result.damage = damage;
            result.cause = harm;
        }
    };
    if (state.hunger <= 0.0f) {
        starveClock += seconds;
        if (starveClock >= kStarveSeconds) {
            starveClock = 0.0f;
            const float floor = around.difficulty == Difficulty::Hard ? 0.0f : (around.difficulty == Difficulty::Normal ? 1.0f : 10.0f);
            if (state.health > floor)
                demand(1.0f, Harm::Hunger);
        }
    } else {
        starveClock = 0.0f;
    }

    if (around.breathing) {
        result.gasped = state.air < 0.35f;
        state.air = std::min(1.0f, state.air + seconds / 2.5f);
        if (state.air < 1.0f)
            result.gasped = false;
        drownClock = 0.0f;
    } else {
        state.air = std::max(0.0f, state.air - seconds / kBreathSeconds);
        if (state.air <= 0.0f) {
            drownClock += seconds;
            if (drownClock >= kDrownSeconds) {
                drownClock = 0.0f;
                demand(2.0f, Harm::Drowning);
            }
        }
    }

    if (around.touchingLava || around.touchingCactus) {
        burnClock += seconds;
        if (burnClock >= kContactSeconds) {
            burnClock = 0.0f;
            demand(around.touchingLava ? 4.0f : 1.0f, around.touchingLava ? Harm::Lava : Harm::Cactus);
        }
    } else {
        burnClock = kContactSeconds;
    }
    return result;
}

float fallDamage(float blocksFallen) noexcept
{
    return std::max(0.0f, std::floor(blocksFallen - kSafeFall + 0.001f));
}
}

#include "Fighter.hpp"

#include <algorithm>
#include <array>

namespace Game {
namespace {
struct WeaponFeel {
    float rest;
    float effort;
    double reach;
    float push;
    std::array<SwingStyle, 3> chain;
    SwingStyle heavy;
    float heavyPower;
};

WeaponFeel feelOf(ToolKind weapon)
{
    using enum SwingStyle;
    switch (weapon) {
        case ToolKind::Dagger:
            return { 0.23f, 5.0f, 2.9, 3.2f, { SlashRight, SlashLeft, Stab }, Stab, 2.6f };
        case ToolKind::Greatsword:
            return { 0.80f, 15.0f, 4.0, 8.0f, { Sweep, SlashLeft, Smash }, Smash, 1.9f };
        case ToolKind::Sword:
            return { 0.38f, 8.0f, 3.5, 5.0f, { SlashRight, SlashLeft, Stab }, Sweep, 2.1f };
        case ToolKind::Axe:
            return { 0.62f, 11.0f, 3.3, 6.4f, { Chop, Chop, Smash }, Smash, 1.9f };
        case ToolKind::None:
            return { 0.32f, 4.0f, 3.0, 4.2f, { Punch, Punch, Punch }, Punch, 1.6f };
        default:
            return { 0.46f, 7.0f, 3.2, 4.6f, { Chop, Chop, Chop }, Chop, 1.6f };
    }
}

constexpr float kRecoverPerSecond = 26.0f;
constexpr float kPauseSeconds = 0.55f;
constexpr float kWindedUntil = 30.0f;
constexpr float kComboSeconds = 0.75f;
constexpr float kChargeSeconds = 0.75f;
constexpr float kLeastCharge = 0.35f;
constexpr float kParrySeconds = 0.22f;
constexpr float kDodgeSeconds = 0.32f;
constexpr float kDodgeRest = 0.65f;
constexpr float kDodgeEffort = 22.0f;
constexpr float kHeavyEffort = 24.0f;
constexpr float kSprintPerSecond = 7.0f;
constexpr float kRiposteSeconds = 1.8f;
constexpr float kShieldShare = 0.85f;
constexpr float kWeaponShare = 0.55f;
}

bool Fighter::spend(float amount, bool endless) noexcept
{
    if (endless)
        return true;
    const bool enough = !empty && energy >= amount;
    energy = std::max(0.0f, energy - amount);
    pause = kPauseSeconds;
    if (energy <= 0.0f)
        empty = true;
    return enough;
}

void Fighter::refresh(float amount) noexcept
{
    energy = std::min(kFullStamina, energy + amount);
    if (energy >= kWindedUntil)
        empty = false;
}

void Fighter::tick(float seconds, bool endless)
{
    resting = std::max(0.0f, resting - seconds);
    evading = std::max(0.0f, evading - seconds);
    dodgeRest = std::max(0.0f, dodgeRest - seconds);
    riposte = std::max(0.0f, riposte - seconds);
    pause = std::max(0.0f, pause - seconds);
    comboClock = std::max(0.0f, comboClock - seconds);
    if (comboClock <= 0.0f)
        combo = 0;
    if (raisedFor >= 0.0f)
        raisedFor += seconds;
    if (endless)
        energy = kFullStamina;
    if (pause <= 0.0f)
        refresh(kRecoverPerSecond * (guarding() ? 0.35f : 1.0f) * seconds);
}

bool Fighter::runs(float seconds, const Skills& skills, bool endless)
{
    if (endless)
        return true;
    if (empty)
        return false;
    const float ease = (1.0f - 0.01f * static_cast<float>(skills.level(Skill::Exploration))) * (skills.has(Boon::LightFeet) ? 0.7f : 1.0f);
    energy = std::max(0.0f, energy - kSprintPerSecond * ease * seconds);
    pause = std::max(pause, 0.25f);
    if (energy <= 0.0f)
        empty = true;
    return !empty;
}

std::optional<Blow> Fighter::strike(ToolKind weapon, const Skills& skills, bool endless)
{
    if (resting > 0.0f)
        return std::nullopt;
    const WeaponFeel feel = feelOf(weapon);
    const bool strong = spend(feel.effort, endless);
    Blow blow;
    blow.step = combo;
    blow.style = feel.chain[static_cast<std::size_t>(combo)];
    blow.seconds = std::clamp(feel.rest * 0.95f, 0.24f, 0.55f);
    blow.reach = feel.reach;
    blow.push = feel.push;
    blow.sweeping = blow.style == SwingStyle::Sweep;
    blow.power = strong ? 1.0f : 0.55f;
    if (combo == 2) {
        blow.power *= 1.25f * (skills.has(Boon::Finisher) ? 1.3f : 1.0f);
        blow.push *= 1.5f;
        blow.stagger = 0.45f;
    }
    resting = feel.rest * (strong ? 1.0f : 1.35f);
    combo = (combo + 1) % 3;
    comboClock = feel.rest + kComboSeconds;
    return blow;
}

void Fighter::charge(float seconds)
{
    if (resting <= 0.0f && !empty)
        charged = std::min(charged + seconds / kChargeSeconds, 1.0f);
}

float Fighter::chargeShare() const noexcept
{
    return charged;
}

std::optional<Blow> Fighter::release(ToolKind weapon, const Skills& skills, bool endless)
{
    const float share = charged;
    charged = 0.0f;
    if (share < kLeastCharge || resting > 0.0f)
        return std::nullopt;
    const WeaponFeel feel = feelOf(weapon);
    const bool strong = spend(kHeavyEffort * share, endless);
    Blow blow;
    blow.style = feel.heavy;
    blow.heavy = true;
    blow.seconds = std::clamp(feel.rest * 1.15f, 0.34f, 0.62f);
    blow.reach = feel.reach + 0.3;
    blow.push = feel.push * 1.7f;
    blow.stagger = share >= 1.0f ? 1.0f : 0.5f;
    blow.sweeping = weapon == ToolKind::Greatsword || skills.has(Boon::WideArc);
    blow.power = (1.0f + (feel.heavyPower - 1.0f) * share) * (strong ? 1.0f : 0.6f);
    resting = feel.rest * 1.25f;
    combo = 0;
    return blow;
}

bool Fighter::cast(float effort, float seconds, bool endless)
{
    if (resting > 0.0f || (empty && !endless))
        return false;
    spend(effort, endless);
    resting = seconds;
    return true;
}

void Fighter::guard(bool raised) noexcept
{
    if (!raised)
        raisedFor = -1.0f;
    else if (raisedFor < 0.0f)
        raisedFor = 0.0f;
}

bool Fighter::dodge(const Skills& skills, bool endless)
{
    if (dodgeRest > 0.0f || (empty && !endless))
        return false;
    spend(kDodgeEffort * (skills.has(Boon::QuickStep) ? 0.6f : 1.0f), endless);
    evading = kDodgeSeconds;
    dodgeRest = kDodgeRest;
    charged = 0.0f;
    return true;
}

Outcome Fighter::defend(float damage, bool fromFront, bool shielded, const Skills& skills, bool endless)
{
    if (untouchable())
        return { Defence::Dodged, 0.0f };
    const float plain = damage * skills.damageTaken();
    if (!guarding() || !fromFront)
        return { Defence::None, plain };
    if (raisedFor <= kParrySeconds * (skills.has(Boon::LongParry) ? 1.6f : 1.0f)) {
        riposte = kRiposteSeconds;
        refresh(12.0f);
        return { Defence::Parried, 0.0f };
    }
    const float effort = (shielded ? 3.2f : 5.0f) * damage * (skills.has(Boon::FirmStance) ? 0.7f : 1.0f);
    if (!spend(effort, endless)) {
        raisedFor = -1.0f;
        resting = std::max(resting, 0.7f);
        return { Defence::Broken, plain * 0.75f };
    }
    return { Defence::Blocked, plain * (1.0f - (shielded ? kShieldShare : kWeaponShare)) };
}

float Fighter::spendRiposte() noexcept
{
    const bool open = riposte > 0.0f;
    riposte = 0.0f;
    return open ? 2.0f : 1.0f;
}
}

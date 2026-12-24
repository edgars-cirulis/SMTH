#include "Creatures.hpp"

#include "Pathfinder.hpp"
#include "game/world/Record.hpp"

#include <algorithm>
#include <cmath>
#include <glm/gtc/quaternion.hpp>
#include <numbers>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Voxel::BlockId;
using Engine::Voxel::BlockView;
using Engine::Voxel::ChunkManager;
using Engine::Voxel::Int3;

constexpr float kPi = std::numbers::pi_v<float>;
constexpr double kActiveRange = 72.0;
constexpr double kForgetRange = 128.0;
constexpr float kDeathSeconds = 0.9f;
constexpr float kJumpSpeed = 8.3f;
constexpr float kHitMoment = 0.62f;
constexpr float kStrikeSeconds = 0.85f;
constexpr float kImmuneSeconds = 0.16f;
constexpr float kChampionHealth = 2.6f;
constexpr float kChampionDamage = 1.35f;
constexpr float kBoltSeconds = 2.2f;
constexpr float kChildhood = 420.0f;
constexpr int kAnimalTarget = 16;
constexpr int kAnimalLimit = 90;
constexpr std::array<int, 4> kMonsterLimit{ 0, 10, 16, 22 };
constexpr std::array<float, 4> kDamageScale{ 0.0f, 0.6f, 1.0f, 1.45f };
constexpr double kArrowGravity = 14.0;
constexpr BodyRules kLegs{ .gravity = 26.0, .drag = 0.0, .groundDrag = 0.0, .buoyancy = 40.0, .stepUp = 0.55 };

Int3 cellOf(const glm::dvec3& position)
{
    return { static_cast<int>(std::floor(position.x)), static_cast<int>(std::floor(position.y + 0.01)),
             static_cast<int>(std::floor(position.z)) };
}

double flatDistance(const glm::dvec3& a, const glm::dvec3& b)
{
    return std::hypot(a.x - b.x, a.z - b.z);
}

float turnTowards(float from, float to, float most)
{
    const float difference = std::remainder(to - from, 2.0f * kPi);
    return from + std::clamp(difference, -most, most);
}

float approach(float value, float target, float amount)
{
    return value < target ? std::min(target, value + amount) : std::max(target, value - amount);
}

bool isHuman(MobKind kind)
{
    return kind == MobKind::Zombie || kind == MobKind::Skeleton || kind == MobKind::Warden;
}

glm::dvec3 headOf(const Mob& mob)
{
    return mob.body.position + glm::dvec3(0.0, mob.body.height * 0.88, 0.0);
}

bool loaded(BlockView& blocks, const glm::dvec3& position)
{
    const Int3 cell = cellOf(position);
    return blocks.columnLoaded(Engine::Voxel::floorDiv(cell.x, Engine::Voxel::ChunkSize),
                               Engine::Voxel::floorDiv(cell.z, Engine::Voxel::ChunkSize));
}
}

Mob* Creatures::spawn(MobKind kind, const glm::dvec3& feet, float heading)
{
    const MobTraits& traits = traitsOf(kind);
    Mob mob;
    mob.id = nextId++;
    mob.kind = kind;
    mob.body.position = feet;
    mob.body.halfWidth = traits.halfWidth;
    mob.body.height = traits.height;
    mob.previous = feet;
    mob.heading = mob.previousHeading = heading;
    mob.health = traits.health;
    mob.voice = dice.range(3.0f, 14.0f);
    mob.decide = dice.range(0.5f, 4.0f);
    if (kind == MobKind::Warden)
        mob.home = feet;
    mobs.push_back(std::move(mob));
    return &mobs.back();
}

float Mob::fullHealth() const noexcept
{
    return traitsOf(kind).health * (champion ? kChampionHealth : 1.0f) + (tame ? 10.0f : 0.0f);
}

std::string Mob::title() const
{
    const std::string name(traitsOf(kind).name);
    if (champion)
        return (summoned ? "Rift " : "Hollow ") + name;
    return childhood > 0.0f ? "Young " + name : name;
}

Mob* Creatures::summon(MobKind kind, const glm::dvec3& feet, bool champion)
{
    Mob* mob = spawn(kind, feet, dice.range(-kPi, kPi));
    mob->champion = champion;
    mob->summoned = true;
    mob->angry = true;
    mob->memory = 90.0f;
    mob->health = mob->fullHealth();
    return mob;
}

int Creatures::summonedLeft() const
{
    return static_cast<int>(std::count_if(mobs.begin(), mobs.end(), [](const Mob& mob) { return mob.summoned && mob.alive(); }));
}

void Creatures::daze(std::uint32_t id, float seconds)
{
    Mob* mob = find(id);
    if (!mob || mob->kind == MobKind::Warden)
        return;
    mob->stagger = std::max(mob->stagger, seconds);
    mob->exposed = std::max(mob->exposed, seconds);
    mob->attackClock = -1.0f;
    mob->attackRest = seconds + 0.4f;
}

std::vector<Mob*> Creatures::facing(const glm::dvec3& from, const glm::vec3& direction, double reach, double leastCosine)
{
    std::vector<Mob*> found;
    const glm::dvec3 line(direction);
    for (Mob& mob : mobs) {
        if (!mob.alive())
            continue;
        const glm::dvec3 way = glm::clamp(from, mob.body.low(), mob.body.high()) - from;
        const double distance = glm::length(way);
        if (distance <= reach && (distance < 0.3 || glm::dot(way / distance, line) >= leastCosine))
            found.push_back(&mob);
    }
    std::sort(found.begin(), found.end(), [&from](const Mob* a, const Mob* b) {
        return glm::distance(from, a->body.position) < glm::distance(from, b->body.position);
    });
    return found;
}

Mob* Creatures::find(std::uint32_t id)
{
    const auto found = std::find_if(mobs.begin(), mobs.end(), [id](const Mob& mob) { return mob.id == id && mob.alive(); });
    return id == 0 || found == mobs.end() ? nullptr : &*found;
}

const Mob* Creatures::warden() const
{
    const auto found = std::find_if(mobs.begin(), mobs.end(), [](const Mob& mob) { return mob.kind == MobKind::Warden && mob.alive(); });
    return found == mobs.end() ? nullptr : &*found;
}

int Creatures::count(bool hostile) const
{
    return static_cast<int>(std::count_if(mobs.begin(), mobs.end(), [hostile](const Mob& mob) {
        return mob.kind != MobKind::Warden && traitsOf(mob.kind).hostile == hostile;
    }));
}

int Creatures::remove(const std::function<bool(const Mob&)>& which)
{
    return static_cast<int>(std::erase_if(mobs, which));
}

void Creatures::clear()
{
    mobs.clear();
    newcomers.clear();
    arrows.clear();
}

bool Creatures::occupies(Int3 cell) const
{
    const glm::dvec3 low(cell.x, cell.y, cell.z);
    return std::any_of(mobs.begin(), mobs.end(),
                       [&](const Mob& mob) { return mob.alive() && mob.body.overlaps(low + 0.02, low + glm::dvec3(0.98)); });
}

Mob* Creatures::aimedAt(const glm::dvec3& from, const glm::vec3& direction, double reach)
{
    Mob* nearest = nullptr;
    const glm::dvec3 line(direction);
    for (Mob& mob : mobs) {
        if (!mob.alive())
            continue;
        const glm::dvec3 low = mob.body.low() - 0.1;
        const glm::dvec3 high = mob.body.high() + 0.1;
        double enter = 0.0;
        double leave = reach;
        for (int axis = 0; axis < 3 && enter <= leave; ++axis) {
            if (std::abs(line[axis]) < 1.0e-9) {
                if (from[axis] < low[axis] || from[axis] > high[axis])
                    leave = -1.0;
                continue;
            }
            double first = (low[axis] - from[axis]) / line[axis];
            double second = (high[axis] - from[axis]) / line[axis];
            if (first > second)
                std::swap(first, second);
            enter = std::max(enter, first);
            leave = std::min(leave, second);
        }
        if (enter <= leave) {
            reach = enter;
            nearest = &mob;
        }
    }
    return nearest;
}

bool Creatures::hit(Mob& mob, float damage, const glm::dvec3& push, bool byPlayer, float stagger)
{
    if (!mob.alive() || (mob.immune > 0.0f && damage < 1000.0f))
        return false;
    mob.health -= damage;
    mob.immune = kImmuneSeconds;
    mob.hurt = 0.32f;
    mob.stagger = std::max(mob.stagger, mob.kind == MobKind::Warden ? 0.0f : stagger * (mob.champion ? 0.5f : 1.0f));
    if (mob.stagger >= 0.4f)
        mob.attackClock = -1.0f;
    mob.crying = true;
    mob.grazing = false;
    const double weight = mob.kind == MobKind::Warden ? 0.08 : (mob.champion ? 0.45 : 1.0);
    mob.body.velocity.x = mob.body.velocity.x * 0.4 + push.x * weight;
    mob.body.velocity.z = mob.body.velocity.z * 0.4 + push.z * weight;
    if (mob.body.grounded)
        mob.body.velocity.y = std::max(mob.body.velocity.y, push.y * weight);
    mob.body.grounded = false;
    mob.path.clear();
    mob.slainByPlayer = byPlayer;
    const MobTraits& traits = traitsOf(mob.kind);
    if (byPlayer) {
        if (traits.hostile || (mob.kind == MobKind::Wolf && !mob.tame)) {
            mob.angry = true;
            mob.memory = 12.0f;
            if (mob.kind == MobKind::Wolf)
                for (Mob& other : mobs)
                    if (other.kind == MobKind::Wolf && !other.tame && glm::distance(other.body.position, mob.body.position) < 14.0) {
                        other.angry = true;
                        other.memory = 12.0f;
                    }
        }
    }
    if (!traits.hostile && mob.kind != MobKind::Wolf) {
        mob.flee = dice.range(4.0f, 7.0f);
        mob.decide = 0.0f;
        for (Mob& other : mobs)
            if (other.kind == mob.kind && other.flee <= 0.0f && glm::distance(other.body.position, mob.body.position) < 9.0) {
                other.flee = dice.range(2.5f, 5.0f);
                other.decide = 0.0f;
            }
    }
    return true;
}

Creatures::Fed Creatures::feed(Mob& mob, ItemId item)
{
    const MobTraits& traits = traitsOf(mob.kind);
    if (traits.food == kNoItem || !mob.alive())
        return Fed::No;
    const bool meat = item == Items::RawBeef || item == Items::RawPork || item == Items::RawMutton || item == Items::RawVenison ||
                      item == Items::RottenFlesh;
    const bool liked = item == traits.food || (mob.kind == MobKind::Wolf && mob.tame && meat) ||
                       (mob.kind == MobKind::Pig && (item == Items::Berries || item == Items::WheatGrain));
    if (!liked)
        return Fed::No;
    if (mob.kind == MobKind::Wolf && !mob.tame) {
        if (mob.angry)
            return Fed::Refused;
        if (!dice.chance(0.4f))
            return Fed::Refused;
        mob.tame = true;
        mob.health = mob.fullHealth();
        return Fed::Tamed;
    }
    const float full = mob.fullHealth();
    if (mob.childhood > 0.0f) {
        mob.childhood = std::max(0.0f, mob.childhood - 60.0f);
        return Fed::Healed;
    }
    if (mob.health < full) {
        mob.health = std::min(full, mob.health + 4.0f);
        return Fed::Healed;
    }
    if (mob.love > 0.0f || mob.loveRest > 0.0f)
        return Fed::No;
    mob.love = 25.0f;
    return Fed::InLove;
}

void Creatures::steer(Mob& mob, Moment& now, const glm::dvec3& towards, float speed)
{
    glm::dvec3 way = towards - mob.body.position;
    way.y = 0.0;
    const double length = glm::length(way);
    if (length < 1.0e-4) {
        brake(mob, now.seconds);
        return;
    }
    way /= length;
    mob.heading = turnTowards(mob.heading, static_cast<float>(std::atan2(way.z, way.x)), 7.0f * now.seconds);
    const glm::dvec3 facing(std::cos(mob.heading), 0.0, std::sin(mob.heading));
    const double aligned = std::max(0.15, glm::dot(facing, way));
    const double pace = speed * aligned * (mob.body.inWater ? 0.55 : 1.0) * (mob.childhood > 0.0f ? 1.15 : 1.0);
    const double grip = 1.0 - std::exp(-(mob.body.grounded || mob.body.inWater ? 11.0 : 2.0) * now.seconds);
    const glm::dvec3 wanted = glm::normalize(facing * 0.4 + way * 0.6) * pace;
    mob.body.velocity.x += (wanted.x - mob.body.velocity.x) * grip;
    mob.body.velocity.z += (wanted.z - mob.body.velocity.z) * grip;

    if (!mob.body.blocked)
        return;
    if (mob.kind == MobKind::Spider) {
        mob.body.velocity.y = std::max(mob.body.velocity.y, 3.4);
        return;
    }
    if (mob.body.inWater) {
        mob.body.velocity.y = std::max(mob.body.velocity.y, 5.4);
        return;
    }
    if (!mob.body.grounded)
        return;
    const glm::dvec3 ahead = mob.body.position + way * (mob.body.halfWidth + 0.35) + glm::dvec3(0.0, 1.05, 0.0);
    if (bodyFits(mob.body, { mob.body.position.x, mob.body.position.y + 1.05, mob.body.position.z }, now.blocks) &&
        bodyFits(mob.body, ahead, now.blocks))
        mob.body.velocity.y = kJumpSpeed;
}

void Creatures::brake(Mob& mob, float seconds)
{
    const double slow = std::exp(-(mob.body.grounded ? 9.0 : 0.6) * seconds);
    mob.body.velocity.x *= slow;
    mob.body.velocity.z *= slow;
}

void Creatures::lookAt(Mob& mob, const glm::dvec3& point, float seconds)
{
    const glm::dvec3 way = point - headOf(mob);
    const float wanted = std::remainder(static_cast<float>(std::atan2(way.z, way.x)) - mob.heading, 2.0f * kPi);
    const float pitch = static_cast<float>(-std::atan2(way.y, std::hypot(way.x, way.z)));
    const float speed = 5.0f * seconds;
    mob.headYaw = approach(mob.headYaw, std::clamp(-wanted, -1.1f, 1.1f), speed);
    mob.headPitch = approach(mob.headPitch, std::clamp(pitch, -0.8f, 0.8f), speed);
}

bool Creatures::walkPath(Mob& mob, Moment& now, float speed)
{
    while (mob.step < mob.path.size()) {
        const Int3 cell = mob.path[mob.step];
        const glm::dvec3 centre(cell.x + 0.5, cell.y, cell.z + 0.5);
        const double close = mob.body.halfWidth > 0.5 ? 0.6 : 0.4;
        if (flatDistance(centre, mob.body.position) < close && std::abs(centre.y - mob.body.position.y) < 1.2) {
            ++mob.step;
            continue;
        }
        steer(mob, now, centre, speed);
        if (centre.y > mob.body.position.y + 0.6 && mob.body.grounded && flatDistance(centre, mob.body.position) < 1.35 &&
            mob.kind != MobKind::Spider)
            mob.body.velocity.y = kJumpSpeed;
        return true;
    }
    return false;
}

void Creatures::roam(Mob& mob, Moment& now)
{
    const MobTraits& traits = traitsOf(mob.kind);
    mob.decide -= now.seconds;
    const bool fleeing = mob.flee > 0.0f;
    const double fromPlayer = glm::distance(mob.body.position, now.player.feet);

    if (mob.tame) {
        const Mob* prey = nullptr;
        for (const Mob& other : mobs)
            if (other.id == mob.prey && other.alive() && other.id != mob.id)
                prey = &other;
        if (prey && glm::distance(prey->body.position, mob.body.position) < 20.0) {
            hunt(mob, now, prey->body.position, prey->body.height);
            return;
        }
        mob.prey = 0;
        mob.alert = approach(mob.alert, 0.0f, 3.0f * now.seconds);
        if (fromPlayer > 26.0 && now.player.grounded) {
            for (int attempt = 0; attempt < 12; ++attempt) {
                const Int3 spot = cellOf(now.player.feet + glm::dvec3(dice.between(-3, 3), 0.0, dice.between(-3, 3)));
                if (standable(spot, 1, now.blocks)) {
                    mob.body.position = { spot.x + 0.5, spot.y, spot.z + 0.5 };
                    mob.previous = mob.body.position;
                    mob.path.clear();
                    break;
                }
            }
        } else if (fromPlayer > 4.5) {
            mob.repath -= now.seconds;
            if (mob.repath <= 0.0f || mob.step >= mob.path.size()) {
                mob.repath = 0.8f;
                mob.path = findPath(cellOf(mob.body.position), cellOf(now.player.feet), { .height = 1 }, now.blocks);
                mob.step = 0;
            }
            if (!walkPath(mob, now, fromPlayer > 9.0 ? traits.runSpeed * 1.15f : traits.runSpeed * 0.7f))
                steer(mob, now, now.player.feet, traits.walkSpeed);
            return;
        }
        lookAt(mob, now.player.eyes, now.seconds);
        brake(mob, now.seconds);
        return;
    }

    const bool tempted = !fleeing && !traits.hostile && mob.childhood <= 0.0f && now.player.holding != kNoItem &&
                         now.player.holding == traits.food && mob.kind != MobKind::Wolf && fromPlayer < 9.0;
    if (tempted) {
        mob.grazing = false;
        lookAt(mob, now.player.eyes, now.seconds);
        if (fromPlayer > 2.2)
            steer(mob, now, now.player.feet, traits.walkSpeed * 1.35f);
        else
            brake(mob, now.seconds);
        return;
    }
    const bool wary = mob.kind == MobKind::Deer && !fleeing && fromPlayer < (now.player.sneaking ? 5.0 : 11.0);
    if (wary) {
        mob.flee = dice.range(3.0f, 5.0f);
        mob.decide = 0.0f;
    }
    if (mob.love > 0.0f) {
        const Mob* mate = nullptr;
        for (const Mob& other : mobs)
            if (other.id != mob.id && other.kind == mob.kind && other.love > 0.0f &&
                glm::distance(other.body.position, mob.body.position) < 18.0)
                mate = &other;
        if (mate) {
            steer(mob, now, mate->body.position, traits.walkSpeed * 1.2f);
            return;
        }
    }

    if (mob.decide <= 0.0f) {
        mob.goal.reset();
        mob.path.clear();
        mob.grazing = false;
        if (fleeing) {
            const glm::dvec3 away = mob.body.position - now.player.feet;
            const auto angle = static_cast<float>(std::atan2(away.z, away.x)) + dice.range(-0.7f, 0.7f);
            mob.goal = mob.body.position + glm::dvec3(std::cos(angle), 0.0, std::sin(angle)) * static_cast<double>(dice.range(7.0f, 13.0f));
            mob.decide = dice.range(0.8f, 1.6f);
        } else if (dice.chance(0.45f)) {
            const float angle = dice.range(0.0f, 2.0f * kPi);
            glm::dvec3 centre = mob.home.value_or(mob.body.position);
            if (mob.childhood > 0.0f)
                for (const Mob& other : mobs)
                    if (other.kind == mob.kind && other.childhood <= 0.0f && glm::distance(other.body.position, mob.body.position) < 16.0)
                        centre = other.body.position;
            mob.goal = centre + glm::dvec3(std::cos(angle), 0.0, std::sin(angle)) * static_cast<double>(dice.range(2.0f, 8.0f));
            mob.decide = dice.range(3.0f, 7.0f);
        } else {
            const Int3 cell = cellOf(mob.body.position);
            const BlockId ground = now.blocks.get(cell.x, cell.y - 1, cell.z);
            mob.grazing = !traits.hostile && mob.kind != MobKind::Wolf && ground == Blocks::Grass && dice.chance(0.6f);
            mob.decide = dice.range(2.5f, 6.5f);
        }
        if (mob.goal) {
            Int3 target = cellOf(*mob.goal);
            for (int dy = 3; dy >= -4; --dy) {
                if (standable({ target.x, target.y + dy, target.z }, 1, now.blocks)) {
                    target.y += dy;
                    break;
                }
            }
            const bool dry = !Engine::Voxel::isWater(now.blocks.get(target.x, target.y, target.z));
            if (dry || mob.body.inWater)
                mob.path =
                    findPath(cellOf(mob.body.position), target,
                             { .height = mob.body.height > 1.0 ? 2 : 1, .drop = fleeing ? 3 : 2, .range = 16, .effort = 260 }, now.blocks);
            mob.step = 0;
        }
    }
    if (!walkPath(mob, now, fleeing ? traits.runSpeed : traits.walkSpeed)) {
        mob.goal.reset();
        brake(mob, now.seconds);
        if (mob.body.inWater)
            mob.decide = std::min(mob.decide, 0.6f);
    }
    if (!mob.grazing && fromPlayer < 7.0 && !fleeing) {
        lookAt(mob, now.player.eyes, now.seconds);
    } else {
        mob.headYaw = approach(mob.headYaw, 0.35f * std::sin(mob.age * 0.7f + static_cast<float>(mob.id)), 1.5f * now.seconds);
        mob.headPitch = approach(mob.headPitch, 0.0f, 1.5f * now.seconds);
    }
}

void Creatures::loose(Mob& mob, Moment& now, const glm::dvec3& target, const glm::dvec3& targetVelocity)
{
    constexpr double speed = 23.0;
    const glm::dvec3 from = headOf(mob) + glm::dvec3(std::cos(mob.heading), -0.15, std::sin(mob.heading)) * 0.5;
    const double time = glm::distance(target, from) / speed;
    const glm::dvec3 aim = target + targetVelocity * (0.7 * time) + glm::dvec3(0.0, 0.5 * kArrowGravity * time * time, 0.0);
    const float spread =
        now.habitat.difficulty == Difficulty::Hard ? 0.02f : (now.habitat.difficulty == Difficulty::Normal ? 0.045f : 0.08f);
    glm::dvec3 way = glm::normalize(aim - from);
    way += glm::dvec3(dice.range(-spread, spread), dice.range(-spread, spread), dice.range(-spread, spread));
    arrows.push_back({ .position = from,
                       .previous = from,
                       .velocity = glm::normalize(way) * speed,
                       .damage = traitsOf(mob.kind).damage * kDamageScale[static_cast<std::size_t>(now.habitat.difficulty)] });
    now.events.bangs.push_back({ CreatureEvents::Noise::Bow, from });
}

void Creatures::strike(Mob& mob, Moment& now, const glm::dvec3& targetFeet, bool targetIsPlayer)
{
    const MobTraits& traits = traitsOf(mob.kind);
    glm::dvec3 away = targetFeet - mob.body.position;
    away.y = 0.0;
    const double distance = glm::length(away);
    away = distance > 1.0e-4 ? away / distance : glm::dvec3(1.0, 0.0, 0.0);
    if (mob.kind == MobKind::Warden) {
        now.events.bangs.push_back({ CreatureEvents::Noise::Slam, mob.body.position });
        const bool caught = targetIsPlayer && now.player.vulnerable && distance < 4.6 && now.player.grounded &&
                            std::abs(targetFeet.y - mob.body.position.y) < 2.0;
        if (caught)
            now.events.strikes.push_back({ static_cast<float>(traits.damage * (distance < 2.8 ? 1.0 : 0.6)) *
                                               kDamageScale[static_cast<std::size_t>(now.habitat.difficulty)],
                                           traits.harm, away * 9.0 + glm::dvec3(0.0, 7.5, 0.0), mob.id });
        return;
    }
    if (distance > traits.reach + 0.45 || std::abs(targetFeet.y - mob.body.position.y) > 1.7)
        return;
    if (targetIsPlayer) {
        if (now.player.vulnerable)
            now.events.strikes.push_back(
                { traits.damage * (mob.champion ? kChampionDamage : 1.0f) * kDamageScale[static_cast<std::size_t>(now.habitat.difficulty)],
                  traits.harm, away * 6.5 + glm::dvec3(0.0, 3.8, 0.0), mob.id });
        return;
    }
    if (Mob* prey = find(mob.prey))
        hit(*prey, traits.damage, away * 5.0 + glm::dvec3(0.0, 3.6, 0.0), mob.tame);
}

void Creatures::hunt(Mob& mob, Moment& now, const glm::dvec3& targetFeet, double targetHeight)
{
    const MobTraits& traits = traitsOf(mob.kind);
    const glm::dvec3 targetHead = targetFeet + glm::dvec3(0.0, targetHeight * 0.85, 0.0);
    const double distance = flatDistance(targetFeet, mob.body.position);
    const double rise = targetFeet.y - mob.body.position.y;
    mob.alert = approach(mob.alert, 1.0f, 4.0f * now.seconds);
    mob.grazing = false;
    lookAt(mob, targetHead, now.seconds);
    const bool sees = seesThrough(headOf(mob), targetHead, now.blocks);
    const bool striking = mob.attackClock >= 0.0f;

    if (mob.kind == MobKind::Skeleton && sees && distance < traits.reach) {
        const float wanted = static_cast<float>(std::atan2(targetFeet.z - mob.body.position.z, targetFeet.x - mob.body.position.x));
        mob.heading = turnTowards(mob.heading, wanted, 6.0f * now.seconds);
        if (distance < 5.0) {
            const glm::dvec3 back = mob.body.position + (mob.body.position - targetFeet);
            const float facing = mob.heading;
            steer(mob, now, { back.x, mob.body.position.y, back.z }, traits.walkSpeed);
            mob.heading = facing;
        } else {
            brake(mob, now.seconds);
        }
        if (!striking && mob.attackRest <= 0.0f) {
            mob.attackClock = 0.0f;
            mob.struck = false;
        }
        return;
    }

    if (mob.champion) {
        mob.special -= now.seconds;
        if (mob.special <= 0.0f && mob.body.grounded && sees && !striking && distance > 3.2 && distance < 7.5 && std::abs(rise) < 2.0) {
            const glm::dvec3 way = glm::normalize(glm::dvec3(targetFeet.x - mob.body.position.x, 0.0, targetFeet.z - mob.body.position.z));
            mob.body.velocity = way * (3.4 + 0.9 * distance) + glm::dvec3(0.0, 7.4, 0.0);
            mob.body.grounded = false;
            mob.heading = static_cast<float>(std::atan2(way.z, way.x));
            mob.special = dice.range(5.0f, 8.0f);
            now.events.calls.push_back({ mob.kind, Voice::Attack, headOf(mob), false });
            return;
        }
    }

    if (mob.kind == MobKind::Warden) {
        mob.special -= now.seconds;
        const float share = mob.health / traits.health;
        const int due = share < 0.3f ? 2 : (share < 0.6f ? 1 : 0);
        if (mob.stage < due) {
            mob.stage = due;
            for (int i = 0; i < 2 + due; ++i) {
                const float angle = dice.range(0.0f, 2.0f * kPi);
                for (double away = 3.5; away > 0.5; away -= 0.5) {
                    const glm::dvec3 place = mob.body.position + glm::dvec3(std::cos(angle) * away, 0.1, std::sin(angle) * away);
                    if (!standable(cellOf(place), 2, now.blocks))
                        continue;
                    Mob helper;
                    helper.kind = i % 2 == 0 ? MobKind::Skeleton : MobKind::Zombie;
                    helper.body.position = place;
                    helper.angry = true;
                    helper.memory = 30.0f;
                    newcomers.push_back(std::move(helper));
                    break;
                }
            }
            now.events.calls.push_back({ mob.kind, Voice::Attack, headOf(mob), false });
        }
    }

    const double reach = traits.reach + (mob.kind == MobKind::Warden ? 0.8 : 0.0);
    if (distance < reach && std::abs(rise) < 1.9 && sees) {
        const float wanted = static_cast<float>(std::atan2(targetFeet.z - mob.body.position.z, targetFeet.x - mob.body.position.x));
        mob.heading = turnTowards(mob.heading, wanted, 7.0f * now.seconds);
        brake(mob, now.seconds);
        if (!striking && mob.attackRest <= 0.0f) {
            mob.attackClock = 0.0f;
            mob.struck = false;
            now.events.calls.push_back({ mob.kind, Voice::Attack, headOf(mob), mob.childhood > 0.0f });
        }
        return;
    }
    if (striking && mob.kind == MobKind::Warden) {
        brake(mob, now.seconds);
        return;
    }
    if (mob.kind == MobKind::Spider && sees && mob.body.grounded && mob.attackRest <= 0.0f && distance > 2.6 && distance < 6.5) {
        const glm::dvec3 way = glm::normalize(glm::dvec3(targetFeet.x - mob.body.position.x, 0.0, targetFeet.z - mob.body.position.z));
        mob.body.velocity = way * (4.0 + 0.7 * distance) + glm::dvec3(0.0, 6.6, 0.0);
        mob.heading = static_cast<float>(std::atan2(way.z, way.x));
        mob.attackRest = 1.2f;
        return;
    }
    if (!mob.body.grounded && mob.kind == MobKind::Spider && !mob.body.blocked)
        return;

    float pace = traits.runSpeed;
    if (mob.kind == MobKind::Warden && distance > 7.0 && mob.special <= 0.0f) {
        pace *= 2.1f;
        if (mob.special < -1.6f)
            mob.special = 7.0f;
    }
    mob.repath -= now.seconds;
    if (mob.repath <= 0.0f || mob.step >= mob.path.size()) {
        mob.repath = dice.range(0.45f, 0.8f);
        mob.path = findPath(
            cellOf(mob.body.position), cellOf(targetFeet),
            { .height = mob.body.height > 2.0 ? 3 : (mob.body.height > 1.0 ? 2 : 1), .drop = 3, .range = 26, .effort = 700 }, now.blocks);
        mob.step = 0;
    }
    if (!walkPath(mob, now, pace))
        steer(mob, now, targetFeet, pace);
}

void Creatures::think(Mob& mob, Moment& now)
{
    const MobTraits& traits = traitsOf(mob.kind);
    mob.attackRest = std::max(0.0f, mob.attackRest - now.seconds);
    mob.flee = std::max(0.0f, mob.flee - now.seconds);
    mob.memory = std::max(0.0f, mob.memory - now.seconds);
    if (mob.attackClock >= 0.0f) {
        const float length =
            mob.kind == MobKind::Warden ? (mob.stage >= 2 ? 1.1f : 1.5f) : (mob.kind == MobKind::Skeleton ? 1.1f : kStrikeSeconds);
        mob.attackClock += now.seconds / length;
        const float moment = mob.kind == MobKind::Warden ? 0.55f : (mob.kind == MobKind::Skeleton ? 0.95f : kHitMoment);
        mob.windup = mob.struck ? 0.0f : std::clamp(mob.attackClock / moment, 0.0f, 1.0f);
        if (!mob.struck && mob.attackClock >= moment) {
            mob.struck = true;
            const Mob* prey = mob.tame ? find(mob.prey) : nullptr;
            if (mob.kind == MobKind::Skeleton)
                loose(mob, now, now.player.eyes - glm::dvec3(0.0, 0.35, 0.0), now.player.velocity);
            else if (prey)
                strike(mob, now, prey->body.position, false);
            else if (!mob.tame)
                strike(mob, now, now.player.feet, true);
        }
        if (mob.attackClock >= 1.0f) {
            mob.attackClock = -1.0f;
            mob.attackRest = traits.attackSeconds * dice.range(0.8f, 1.2f);
        }
    }
    if (mob.attackClock < 0.0f)
        mob.windup = 0.0f;
    if (mob.stagger > 0.0f) {
        mob.stagger -= now.seconds;
        brake(mob, 0.35f * now.seconds);
        return;
    }

    const double distance = glm::distance(mob.body.position, now.player.feet);
    const bool peaceful = now.habitat.difficulty == Difficulty::Peaceful;
    bool hunts = now.player.vulnerable && !peaceful && !mob.tame && (traits.hostile || mob.angry);
    if (mob.kind == MobKind::Spider && mob.lit && !mob.angry)
        hunts = false;
    if (mob.kind == MobKind::Warden) {
        const double strayed = mob.home ? flatDistance(*mob.home, now.player.feet) : 0.0;
        if (strayed > 24.0 || (!mob.angry && (distance > 11.0 || std::abs(now.player.feet.y - mob.body.position.y) > 4.0)))
            hunts = false;
        if (!hunts && mob.angry && strayed > 24.0) {
            mob.angry = false;
            mob.stage = 0;
        }
        if (!hunts)
            mob.health = std::min(traits.health, mob.health + 6.0f * now.seconds);
        else
            mob.angry = true;
    }
    if (hunts) {
        const double sight = traits.sight * (now.player.sneaking && !mob.angry ? 0.45 : 1.0);
        const bool notices =
            distance < sight && (mob.memory > 0.0f || mob.alert > 0.5f || seesThrough(headOf(mob), now.player.eyes, now.blocks));
        if (notices)
            mob.memory = std::max(mob.memory, 5.0f);
        hunts = mob.memory > 0.0f && distance < traits.sight * 2.0;
    }
    if (hunts) {
        hunt(mob, now, now.player.feet, now.player.height);
        return;
    }
    if (mob.kind != MobKind::Warden && mob.memory <= 0.0f)
        mob.angry = false;
    if (!mob.tame || mob.prey == 0)
        mob.alert = approach(mob.alert, 0.0f, 2.0f * now.seconds);
    roam(mob, now);
}

void Creatures::live(Mob& mob, Moment& now)
{
    mob.previous = mob.body.position;
    mob.previousHeading = mob.heading;
    mob.age += now.seconds;
    mob.hurt = std::max(0.0f, mob.hurt - now.seconds);
    mob.immune = std::max(0.0f, mob.immune - now.seconds);
    mob.exposed = std::max(0.0f, mob.exposed - now.seconds);
    if (mob.crying) {
        mob.crying = false;
        now.events.calls.push_back({ mob.kind, mob.alive() ? Voice::Hurt : Voice::Death, headOf(mob), mob.childhood > 0.0f });
    }
    if (!mob.alive()) {
        mob.death += now.seconds;
        brake(mob, now.seconds);
        moveBody(mob.body, now.seconds, kLegs, now.blocks);
        return;
    }
    const MobTraits& traits = traitsOf(mob.kind);
    if (mob.childhood > 0.0f)
        mob.childhood = std::max(0.0f, mob.childhood - now.seconds);
    mob.body.halfWidth = traits.halfWidth * mob.scale();
    mob.body.height = traits.height * mob.scale();
    mob.love = std::max(0.0f, mob.love - now.seconds);
    mob.loveRest = std::max(0.0f, mob.loveRest - now.seconds);

    think(mob, now);
    if (mob.kind == MobKind::Chicken && mob.body.velocity.y < -2.4)
        mob.body.velocity.y = -2.4;
    moveBody(mob.body, now.seconds, kLegs, now.blocks);
    if (mob.body.landedFrom > 4.0 && mob.kind != MobKind::Chicken && mob.kind != MobKind::Spider)
        hit(mob, fallDamage(static_cast<float>(mob.body.landedFrom)), {}, false);
    if (mob.body.inLava)
        hit(mob, 4.0f, {}, false);
    if (mob.burn > 0.0f) {
        mob.burn -= now.seconds;
        if (std::fmod(mob.burn, 1.0f) < now.seconds)
            hit(mob, 2.0f, {}, false);
        if (mob.body.inWater)
            mob.burn = 0.0f;
    }

    const auto pace = static_cast<float>(std::hypot(mob.body.velocity.x, mob.body.velocity.z));
    const float stride = isHuman(mob.kind) ? 2.6f : 3.2f / static_cast<float>(std::max(0.55, traits.height * mob.scale()));
    mob.walkPhase = std::remainder(mob.walkPhase + pace * now.seconds * stride, 4.0f * kPi);
    mob.walkAmount += (std::clamp(pace / (traits.walkSpeed * 1.4f), 0.0f, 1.25f) - mob.walkAmount) * (1.0f - std::exp(-9.0f * now.seconds));
    mob.graze = approach(mob.graze, mob.grazing ? 1.0f : 0.0f, 1.6f * now.seconds);

    mob.voice -= now.seconds;
    if (mob.voice <= 0.0f) {
        mob.voice = dice.range(7.0f, 20.0f);
        now.events.calls.push_back({ mob.kind, Voice::Idle, headOf(mob), mob.childhood > 0.0f });
    }
}

void Creatures::separate()
{
    for (std::size_t i = 0; i < mobs.size(); ++i) {
        for (std::size_t j = i + 1; j < mobs.size(); ++j) {
            Mob& a = mobs[i];
            Mob& b = mobs[j];
            if (!a.alive() || !b.alive() || std::abs(a.body.position.y - b.body.position.y) > 1.5)
                continue;
            glm::dvec3 between = b.body.position - a.body.position;
            between.y = 0.0;
            const double room = a.body.halfWidth + b.body.halfWidth;
            const double distance = glm::length(between);
            if (distance >= room || distance < 1.0e-5)
                continue;
            const glm::dvec3 push = between / distance * ((room - distance) * 2.2);
            if (a.kind != MobKind::Warden)
                a.body.velocity -= push;
            if (b.kind != MobKind::Warden)
                b.body.velocity += push;
        }
    }
}

void Creatures::breed(Moment& now)
{
    for (std::size_t i = 0; i < mobs.size(); ++i) {
        for (std::size_t j = i + 1; j < mobs.size(); ++j) {
            Mob& a = mobs[i];
            Mob& b = mobs[j];
            if (a.kind != b.kind || a.love <= 0.0f || b.love <= 0.0f || glm::distance(a.body.position, b.body.position) > 1.9)
                continue;
            a.love = b.love = 0.0f;
            a.loveRest = b.loveRest = 240.0f;
            Mob child;
            child.kind = a.kind;
            child.tame = a.tame && b.tame;
            child.childhood = kChildhood;
            child.body.position = 0.5 * (a.body.position + b.body.position);
            for (int more = now.habitat.twins ? 2 : 1; more > 0; --more)
                newcomers.push_back(child);
            now.events.bangs.push_back({ CreatureEvents::Noise::Birth, a.body.position });
            ++now.events.births;
        }
    }
}

void Creatures::fly(Moment& now)
{
    for (FlyingArrow& arrow : arrows) {
        arrow.previous = arrow.position;
        arrow.age += now.seconds;
        if (arrow.bolt && arrow.age > kBoltSeconds)
            arrow.age = 1.0e6f;
        if (arrow.stuck) {
            const Int3 cell{ static_cast<int>(std::floor(arrow.position.x)), static_cast<int>(std::floor(arrow.position.y)),
                             static_cast<int>(std::floor(arrow.position.z)) };
            if (arrow.fromPlayer && arrow.age > 0.6f && glm::distance(arrow.position, now.player.feet + glm::dvec3(0.0, 0.9, 0.0)) < 1.6) {
                ++now.events.arrowsPicked;
                arrow.age = 1.0e6f;
            }
            const glm::dvec3 ahead = arrow.position + glm::normalize(arrow.velocity) * 0.3;
            const bool held = !now.blocks.boxes(cell.x, cell.y, cell.z, Engine::Voxel::BoxKind::Collision).empty() ||
                              !now.blocks
                                   .boxes(static_cast<int>(std::floor(ahead.x)), static_cast<int>(std::floor(ahead.y)),
                                          static_cast<int>(std::floor(ahead.z)), Engine::Voxel::BoxKind::Collision)
                                   .empty();
            if (!held)
                arrow.stuck = false;
            continue;
        }
        arrow.velocity.y -= (arrow.bolt ? 0.0 : kArrowGravity) * now.seconds;
        const bool wet = Engine::Voxel::isWater(now.blocks.get(static_cast<int>(std::floor(arrow.position.x)),
                                                               static_cast<int>(std::floor(arrow.position.y)),
                                                               static_cast<int>(std::floor(arrow.position.z))));
        arrow.velocity *= std::exp(-(wet ? 5.0 : 0.15) * now.seconds);
        const glm::dvec3 travel = arrow.velocity * static_cast<double>(now.seconds);
        const int steps = std::max(1, static_cast<int>(std::ceil(glm::length(travel) / 0.12)));
        for (int i = 0; i < steps && !arrow.stuck && arrow.age < 1.0e5f; ++i) {
            const glm::dvec3 next = arrow.position + travel / static_cast<double>(steps);
            const Int3 cell{ static_cast<int>(std::floor(next.x)), static_cast<int>(std::floor(next.y)),
                             static_cast<int>(std::floor(next.z)) };
            for (const Engine::Voxel::Box& box : now.blocks.boxes(cell.x, cell.y, cell.z, Engine::Voxel::BoxKind::Collision)) {
                const glm::dvec3 inside = (next - glm::dvec3(cell.x, cell.y, cell.z)) * 16.0;
                if (inside.x >= box.x0 && inside.x <= box.x1 && inside.y >= box.y0 && inside.y <= box.y1 && inside.z >= box.z0 &&
                    inside.z <= box.z1)
                    arrow.stuck = true;
            }
            if (arrow.stuck) {
                arrow.age = arrow.bolt ? 1.0e6f : 0.0f;
                now.events.bangs.push_back({ CreatureEvents::Noise::ArrowLands, next });
                break;
            }
            arrow.position = next;
            const glm::dvec3 push = glm::normalize(arrow.velocity) * 4.5 + glm::dvec3(0.0, 2.6, 0.0);
            if (arrow.fromPlayer) {
                for (Mob& mob : mobs) {
                    if (!mob.alive() || !mob.body.overlaps(next - 0.12, next + 0.12))
                        continue;
                    const bool precise = !arrow.bolt && mob.body.height > 0.8 && next.y > mob.body.position.y + 0.78 * mob.body.height;
                    const float damage = arrow.damage * (precise ? 1.5f : 1.0f) * (mob.exposed > 0.0f ? 1.35f : 1.0f);
                    if (hit(mob, damage, push, true, arrow.bolt ? 0.5f : 0.22f)) {
                        now.events.bangs.push_back({ CreatureEvents::Noise::ArrowLands, next });
                        now.events.wounds.push_back({ mob.id, next, damage, precise, arrow.spare });
                    }
                    arrow.age = 1.0e6f;
                    break;
                }
            } else if (now.player.vulnerable) {
                const glm::dvec3 low = now.player.feet - glm::dvec3(0.36, 0.0, 0.36);
                const glm::dvec3 high = now.player.feet + glm::dvec3(0.36, now.player.height, 0.36);
                if (glm::all(glm::greaterThan(next, low)) && glm::all(glm::lessThan(next, high))) {
                    now.events.strikes.push_back({ arrow.damage, Harm::Skeleton, push, 0 });
                    arrow.age = 1.0e6f;
                }
            }
        }
    }
    std::erase_if(arrows, [](const FlyingArrow& arrow) {
        return arrow.age > (arrow.stuck ? (arrow.fromPlayer ? 90.0f : 12.0f) : 20.0f) || arrow.position.y < -80.0;
    });
}

void Creatures::sampleLight(const ChunkManager& world, const Habitat& habitat, float seconds)
{
    const std::size_t batch = std::min<std::size_t>(mobs.size(), 4);
    for (std::size_t i = 0; i < batch; ++i) {
        Mob& mob = mobs[lightCursor++ % mobs.size()];
        const Int3 cell = cellOf(headOf(mob));
        const std::uint8_t light = world.getLight(cell.x, cell.y, cell.z);
        if (light == Engine::Voxel::kUnknownLight)
            continue;
        const float sky = static_cast<float>(Engine::Voxel::skyLightOf(light)) / static_cast<float>(Engine::Voxel::MaxLight);
        const float lamp = static_cast<float>(Engine::Voxel::blockLightOf(light)) / static_cast<float>(Engine::Voxel::MaxLight);
        mob.lit = std::max(sky * habitat.daylight, lamp) > 0.55f;
        if (traitsOf(mob.kind).burns && !mob.summoned && sky > 0.95f && habitat.daylight > 0.75f && !habitat.raining && !mob.body.inWater)
            mob.burn = std::max(mob.burn, 3.0f + seconds);
    }
}

CreatureEvents Creatures::tick(float seconds, const ChunkManager& world, const Quarry& player, const Habitat& habitat)
{
    CreatureEvents events;
    sampleLight(world, habitat, seconds);
    world.read([&](BlockView& blocks) {
        Moment now{ seconds, player, habitat, events, blocks };
        for (Mob& mob : mobs) {
            const double distance = glm::distance(mob.body.position, player.feet);
            if (distance > kActiveRange || !loaded(blocks, mob.body.position)) {
                mob.previous = mob.body.position;
                mob.previousHeading = mob.heading;
                continue;
            }
            live(mob, now);
        }
        separate();
        breed(now);
        fly(now);
    });
    for (Mob& mob : mobs) {
        if (mob.alive() || mob.death <= 0.0f || mob.stage < 0)
            continue;
        mob.stage = -1;
        const MobTraits& traits = traitsOf(mob.kind);
        CreatureEvents::Fallen fallen{ mob.kind, mob.body.position, {}, 0, mob.slainByPlayer, mob.champion, mob.summoned };
        if (mob.childhood <= 0.0f) {
            fallen.loot = mobLoot(mob.kind, dice.next(), mob.burn > 0.0f);
            fallen.experience = mob.slainByPlayer ? traits.experience * (mob.champion ? 4 : 1) : 0;
            if (mob.champion)
                fallen.loot.push_back(
                    { dice.chance(0.5f) ? Items::GoldIngot : Items::AetherShard, static_cast<std::uint8_t>(dice.between(1, 3)), 0 });
        }
        events.fallen.push_back(std::move(fallen));
    }
    for (Mob& helper : newcomers) {
        Mob* born = spawn(helper.kind, helper.body.position, dice.range(-kPi, kPi));
        born->childhood = helper.childhood;
        born->tame = helper.tame;
        born->angry = helper.angry;
        born->memory = helper.memory;
    }
    newcomers.clear();

    const bool peaceful = habitat.difficulty == Difficulty::Peaceful || !habitat.monsters;
    std::erase_if(mobs, [&](const Mob& mob) {
        if (!mob.alive())
            return mob.death > kDeathSeconds;
        if (mob.body.position.y < -90.0)
            return true;
        const MobTraits& traits = traitsOf(mob.kind);
        if (!traits.hostile || mob.kind == MobKind::Warden)
            return false;
        const double distance = glm::distance(mob.body.position, player.feet);
        return peaceful || distance > kForgetRange || (distance > 44.0 && mob.lit && mob.age > 30.0f && !mob.summoned);
    });
    populateClock += seconds;
    if (populateClock >= 0.5f) {
        populateClock = 0.0f;
        populate(world, player, habitat);
    }
    return events;
}

void Creatures::populate(const ChunkManager& world, const Quarry& player, const Habitat& habitat)
{
    if (habitat.monsters && player.vulnerable && habitat.difficulty != Difficulty::Peaceful) {
        const int limit = kMonsterLimit[static_cast<std::size_t>(habitat.difficulty)];
        const int nearby = static_cast<int>(std::count_if(mobs.begin(), mobs.end(), [&](const Mob& mob) {
            return traitsOf(mob.kind).hostile && glm::distance(mob.body.position, player.feet) < kForgetRange;
        }));
        for (int attempt = 0; attempt < 6 && nearby < limit; ++attempt)
            if (trySpawnMonster(world, player, habitat))
                break;
    }
    if (habitat.animals) {
        const int nearby = static_cast<int>(std::count_if(mobs.begin(), mobs.end(), [&](const Mob& mob) {
            return !traitsOf(mob.kind).hostile && !mob.tame && glm::distance(mob.body.position, player.feet) < 96.0;
        }));
        if (nearby < kAnimalTarget && dice.chance(0.12f))
            trySpawnHerd(world, player, habitat, false);
        if (count(false) > kAnimalLimit) {
            auto farthest = mobs.end();
            double most = 160.0;
            for (auto mob = mobs.begin(); mob != mobs.end(); ++mob) {
                const double distance = glm::distance(mob->body.position, player.feet);
                if (!traitsOf(mob->kind).hostile && !mob->tame && distance > most) {
                    most = distance;
                    farthest = mob;
                }
            }
            if (farthest != mobs.end())
                mobs.erase(farthest);
        }
    }
}

bool Creatures::trySpawnMonster(const ChunkManager& world, const Quarry& player, const Habitat& habitat)
{
    const float angle = dice.range(0.0f, 2.0f * kPi);
    const float distance = dice.range(24.0f, 58.0f);
    const int x = static_cast<int>(std::floor(player.feet.x + std::cos(angle) * distance));
    const int z = static_cast<int>(std::floor(player.feet.z + std::sin(angle) * distance));
    const int start = static_cast<int>(std::floor(player.feet.y)) + dice.between(-22, 22);
    std::optional<Int3> spot = world.read([&](BlockView& blocks) -> std::optional<Int3> {
        if (!loaded(blocks, { x, start, z }))
            return std::nullopt;
        for (int y = start; y > start - 16; --y) {
            const Int3 cell{ x, y, z };
            const Engine::Voxel::BlockDefinition& floor = Engine::Voxel::blockDefinition(blocks.get(x, y - 1, z));
            if (floor.solid && floor.occludesFaces && floor.shape == Engine::Voxel::BlockShape::Cube &&
                blocks.get(x, y, z) == Engine::Voxel::Air && standable(cell, 2, blocks))
                return cell;
        }
        return std::nullopt;
    });
    if (!spot)
        return false;
    const std::uint8_t light = world.getLight(spot->x, spot->y, spot->z);
    if (light == Engine::Voxel::kUnknownLight || Engine::Voxel::blockLightOf(light) > 1)
        return false;
    const float sky = static_cast<float>(Engine::Voxel::skyLightOf(light)) / static_cast<float>(Engine::Voxel::MaxLight);
    if (sky * habitat.daylight > dice.range(0.05f, 0.35f))
        return false;
    const glm::dvec3 place(spot->x + 0.5, spot->y, spot->z + 0.5);
    if (glm::distance(place, player.feet) < 22.0)
        return false;
    const float roll = dice.unit();
    const MobKind kind = roll < 0.48f ? MobKind::Zombie : (roll < 0.76f ? MobKind::Skeleton : MobKind::Spider);
    const int pack = kind == MobKind::Zombie ? dice.between(1, 3) : 1;
    for (int i = 0; i < pack; ++i) {
        Mob* mob = spawn(kind, place + glm::dvec3(0.02 * i, 0.0, 0.02 * i), dice.range(-kPi, kPi));
        if (i == 0 && kind != MobKind::Spider && dice.chance(0.05f)) {
            mob->champion = true;
            mob->health = mob->fullHealth();
        }
    }
    return true;
}

bool Creatures::trySpawnHerd(const ChunkManager& world, const Quarry& player, const Habitat& habitat, bool anywhere)
{
    const float angle = dice.range(0.0f, 2.0f * kPi);
    const float distance = anywhere ? dice.range(10.0f, 60.0f) : dice.range(38.0f, 66.0f);
    const glm::vec3 way(std::cos(angle), 0.0f, std::sin(angle));
    if (!anywhere && glm::dot(way, glm::normalize(glm::vec3(player.looking.x, 0.0f, player.looking.z) + glm::vec3(1.0e-4f))) > 0.35f)
        return false;
    const int x = static_cast<int>(std::floor(player.feet.x + way.x * distance));
    const int z = static_cast<int>(std::floor(player.feet.z + way.z * distance));
    if (!habitat.biome)
        return false;
    const std::vector<MobKind> choices = animalsOf(habitat.biome(x, z));
    if (choices.empty())
        return false;
    const MobKind kind = choices[static_cast<std::size_t>(dice.between(0, static_cast<int>(choices.size()) - 1))];
    const int herd = kind == MobKind::Deer || kind == MobKind::Wolf ? dice.between(1, 3) : dice.between(2, 4);
    std::vector<glm::dvec3> places;
    const int base = static_cast<int>(std::floor(player.feet.y));
    world.read([&](BlockView& blocks) {
        for (int i = 0; i < herd * 3 && static_cast<int>(places.size()) < herd; ++i) {
            const int px = x + dice.between(-5, 5);
            const int pz = z + dice.between(-5, 5);
            if (!loaded(blocks, { px, base, pz }))
                return;
            for (int y = base + 40; y > base - 40; --y) {
                const BlockId ground = blocks.get(px, y - 1, pz);
                if (ground == Engine::Voxel::Air || Engine::Voxel::isPlant(ground))
                    continue;
                const bool grassy =
                    ground == Blocks::Grass || ground == Blocks::DryGrass || ground == Blocks::SnowyGrass || ground == Blocks::Podzol;
                if (grassy && standable({ px, y, pz }, 2, blocks))
                    places.emplace_back(px + 0.5, y, pz + 0.5);
                break;
            }
        }
    });
    for (const glm::dvec3& place : places) {
        Mob* mob = spawn(kind, place, dice.range(-kPi, kPi));
        if (kind != MobKind::Wolf && dice.chance(0.12f))
            mob->childhood = kChildhood;
    }
    return !places.empty();
}

void Creatures::spawnNear(const ChunkManager& world, const Quarry& player, const Habitat& habitat, int herds)
{
    if (!habitat.animals)
        return;
    int placed = 0;
    for (int attempt = 0; attempt < herds * 8 && placed < herds; ++attempt)
        placed += trySpawnHerd(world, player, habitat, true) ? 1 : 0;
}

void Creatures::append(std::vector<Engine::Render::AvatarInstance>& out,
                       const glm::dvec3& origin,
                       const glm::dvec3& eyes,
                       const glm::vec3& looking,
                       float blend,
                       float timeSeconds,
                       const LightQuery& light) const
{
    constexpr double kShown = 96.0;
    constexpr double kShadowReach = 14.0;
    for (const Mob& mob : mobs) {
        const glm::dvec3 feet = glm::mix(mob.previous, mob.body.position, static_cast<double>(blend));
        const glm::dvec3 way = feet - eyes;
        const double distance = glm::length(way);
        if (distance > kShown || (distance > kShadowReach && glm::dot(glm::vec3(way / distance), looking) < 0.25f))
            continue;
        MobPose pose;
        pose.heading = mob.previousHeading + std::remainder(mob.heading - mob.previousHeading, 2.0f * kPi) * blend;
        pose.headYaw = mob.headYaw;
        pose.headPitch = mob.headPitch;
        pose.walkPhase = mob.walkPhase;
        pose.walkAmount = mob.walkAmount;
        pose.attack = std::max(0.0f, mob.attackClock);
        pose.graze = mob.graze;
        pose.alert = mob.alert;
        pose.death = mob.alive() ? 0.0f : mob.death;
        pose.scale = mob.scale();
        pose.time = timeSeconds + static_cast<float>(mob.id % 97) * 1.7f;
        pose.airborne = !mob.body.grounded && !mob.body.inWater;
        pose.collar = mob.tame;
        const BlockLight around = light(feet + glm::dvec3(0.0, 0.6 * mob.body.height, 0.0));
        std::uint32_t tint = 0;
        if (mob.hurt > 0.0f || !mob.alive())
            tint = packTint(0xd02018, 0.34f);
        else if (mob.exposed > 0.0f)
            tint = packTint(0xf6e27a, 0.22f + 0.10f * std::sin(timeSeconds * 16.0f));
        else if (mob.windup > 0.25f && traitsOf(mob.kind).hostile)
            tint = packTint(0xff5a1e, 0.34f * mob.windup * mob.windup);
        else if (mob.burn > 0.0f)
            tint = packTint(0xff8a20, 0.25f + 0.2f * std::sin(timeSeconds * 21.0f));
        else if (mob.love > 0.0f)
            tint = packTint(0xff7090, 0.12f + 0.08f * std::sin(timeSeconds * 5.0f));
        else if (mob.champion)
            tint = packTint(mob.summoned ? 0x40c8f0 : 0xd8b04a, 0.20f + 0.06f * std::sin(timeSeconds * 3.0f));
        appendMob(out, mob.kind, pose, glm::vec3(feet - origin), around, tint);
        if (mob.kind == MobKind::Skeleton && mob.alive()) {
            const glm::vec3 facing(std::cos(pose.heading), 0.0f, std::sin(pose.heading));
            const glm::vec3 side(-facing.z, 0.0f, facing.x);
            const glm::quat turn =
                glm::angleAxis(0.5f * kPi - pose.heading, glm::vec3(0, 1, 0)) * glm::angleAxis(-0.5f * kPi, glm::vec3(0, 1, 0));
            const glm::vec3 raised = facing * 0.62f + glm::vec3(0.0f, 1.42f, 0.0f) - side * 0.12f;
            const glm::vec3 lowered = facing * 0.10f + glm::vec3(0.0f, 0.78f, 0.0f) - side * 0.34f;
            appendItem(out, itemModel(Items::Bow), { glm::vec3(feet - origin) + glm::mix(lowered, raised, mob.alert), turn, 0.85f },
                       around);
        }
    }
    for (const FlyingArrow& arrow : arrows) {
        const glm::dvec3 position = glm::mix(arrow.previous, arrow.position, static_cast<double>(blend));
        if (glm::distance(position, eyes) > kShown)
            continue;
        const glm::vec3 way = glm::normalize(glm::vec3(arrow.velocity));
        const glm::vec3 up(0.0f, 1.0f, 0.0f);
        const glm::vec3 axis = glm::cross(up, way);
        const float length = glm::length(axis);
        const glm::quat turn =
            length < 1.0e-4f ? glm::quat(1.0f, 0.0f, 0.0f, 0.0f) : glm::angleAxis(std::acos(std::clamp(way.y, -1.0f, 1.0f)), axis / length);
        if (arrow.bolt)
            appendItem(out, itemModel(Items::AetherShard), { glm::vec3(position - origin), turn, 0.42f }, { 1.0f, 1.0f });
        else
            appendItem(out, itemModel(Items::Arrow), { glm::vec3(position - origin) - way * 0.25f, turn, 0.62f }, light(position));
    }
}

std::string Creatures::save() const
{
    std::string text;
    for (const Mob& mob : mobs) {
        const MobTraits& traits = traitsOf(mob.kind);
        if (!mob.alive() || (traits.hostile && mob.kind != MobKind::Warden))
            continue;
        Record line;
        line.set("x", mob.body.position.x);
        line.set("y", mob.body.position.y);
        line.set("z", mob.body.position.z);
        line.set("h", mob.heading);
        line.set("life", mob.health);
        line.set("young", mob.childhood);
        line.set("tame", mob.tame);
        std::string packed = line.text();
        std::replace(packed.begin(), packed.end(), '\n', ' ');
        text += std::string(traits.key) + " " + packed + "\n";
    }
    return text;
}

void Creatures::load(const std::string& text)
{
    for (const std::string_view row : splitText(text, '\n')) {
        const std::size_t split = row.find(' ');
        const std::optional<MobKind> kind = split == std::string_view::npos ? std::nullopt : findMob(row.substr(0, split));
        if (!kind)
            continue;
        std::string fields(row.substr(split + 1));
        std::replace(fields.begin(), fields.end(), ' ', '\n');
        const Record line = Record::parse(fields);
        const glm::dvec3 feet{ line.get("x", 0.0), line.get("y", 0.0), line.get("z", 0.0) };
        const float heading = line.get("h", 0.0f);
        const float life = line.get("life", traitsOf(*kind).health);
        const float young = line.get("young", 0.0f);
        if (!std::isfinite(feet.x) || !std::isfinite(feet.y) || !std::isfinite(feet.z) || !std::isfinite(heading) || !std::isfinite(life) ||
            !std::isfinite(young))
            continue;
        Mob* mob = spawn(*kind, feet, heading);
        mob->tame = line.get("tame", false);
        mob->health = std::clamp(life, 1.0f, mob->fullHealth());
        mob->childhood = std::clamp(young, 0.0f, kChildhood);
    }
}
}

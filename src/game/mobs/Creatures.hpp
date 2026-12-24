#pragma once

#include "Body.hpp"
#include "MobKinds.hpp"
#include "MobModels.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "game/Dice.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace Game {
struct Mob {
    std::uint32_t id = 0;
    MobKind kind = MobKind::Cow;
    Body body;
    glm::dvec3 previous{ 0.0 };
    float heading = 0.0f;
    float previousHeading = 0.0f;
    float headYaw = 0.0f;
    float headPitch = 0.0f;
    float health = 10.0f;
    float age = 0.0f;
    float childhood = 0.0f;
    float walkPhase = 0.0f;
    float walkAmount = 0.0f;
    float alert = 0.0f;
    float graze = 0.0f;
    float hurt = 0.0f;
    float stagger = 0.0f;
    float immune = 0.0f;
    float exposed = 0.0f;
    float windup = 0.0f;
    float death = 0.0f;
    float attackClock = -1.0f;
    float attackRest = 0.0f;
    float decide = 0.0f;
    float repath = 0.0f;
    float flee = 0.0f;
    float memory = 0.0f;
    float love = 0.0f;
    float loveRest = 0.0f;
    float burn = 0.0f;
    float voice = 6.0f;
    float special = 4.0f;
    std::uint32_t prey = 0;
    int stage = 0;
    bool angry = false;
    bool tame = false;
    bool grazing = false;
    bool struck = false;
    bool lit = false;
    bool slainByPlayer = false;
    bool crying = false;
    bool champion = false;
    bool summoned = false;
    std::optional<glm::dvec3> goal;
    std::optional<glm::dvec3> home;
    std::vector<Engine::Voxel::Int3> path;
    std::size_t step = 0;

    float scale() const noexcept { return childhood > 0.0f ? 0.55f : (champion ? 1.22f : 1.0f); }
    float fullHealth() const noexcept;
    std::string title() const;
    bool alive() const noexcept { return health > 0.0f; }
};

struct FlyingArrow {
    glm::dvec3 position{ 0.0 };
    glm::dvec3 previous{ 0.0 };
    glm::dvec3 velocity{ 0.0 };
    float damage = 3.0f;
    float age = 0.0f;
    bool fromPlayer = false;
    bool stuck = false;
    bool bolt = false;
    bool spare = false;
};

struct Quarry {
    glm::dvec3 feet{ 0.0 };
    glm::dvec3 eyes{ 0.0 };
    glm::dvec3 velocity{ 0.0 };
    glm::vec3 looking{ 1.0f, 0.0f, 0.0f };
    double height = 1.8;
    bool vulnerable = true;
    bool grounded = true;
    bool sneaking = false;
    ItemId holding = kNoItem;
};

struct Habitat {
    float daylight = 1.0f;
    bool raining = false;
    Difficulty difficulty = Difficulty::Normal;
    bool monsters = true;
    bool animals = true;
    bool twins = false;
    std::function<Engine::Voxel::Biome(int, int)> biome;
};

struct CreatureEvents {
    struct Strike {
        float damage = 0.0f;
        Harm harm = Harm::Zombie;
        glm::dvec3 push{ 0.0 };
        std::uint32_t attacker = 0;
    };
    struct Wound {
        std::uint32_t mob = 0;
        glm::dvec3 position{ 0.0 };
        float damage = 0.0f;
        bool precise = false;
        bool spare = false;
    };
    struct Call {
        MobKind kind = MobKind::Cow;
        Voice voice = Voice::Idle;
        glm::dvec3 position{ 0.0 };
        bool child = false;
    };
    struct Fallen {
        MobKind kind = MobKind::Cow;
        glm::dvec3 position{ 0.0 };
        std::vector<ItemStack> loot;
        int experience = 0;
        bool byPlayer = false;
        bool champion = false;
        bool summoned = false;
    };
    enum class Noise : std::uint8_t { Bow, ArrowLands, Slam, Birth };
    struct Bang {
        Noise noise = Noise::Bow;
        glm::dvec3 position{ 0.0 };
    };
    std::vector<Strike> strikes;
    std::vector<Wound> wounds;
    std::vector<Call> calls;
    std::vector<Fallen> fallen;
    std::vector<Bang> bangs;
    int arrowsPicked = 0;
    int births = 0;
};

class Creatures {
   public:
    explicit Creatures(std::uint64_t seed = 1) : dice(seed) {}

    CreatureEvents tick(float seconds, const Engine::Voxel::ChunkManager& world, const Quarry& player, const Habitat& habitat);

    Mob* spawn(MobKind kind, const glm::dvec3& feet, float heading = 0.0f);
    Mob* summon(MobKind kind, const glm::dvec3& feet, bool champion);
    int summonedLeft() const;
    Mob* find(std::uint32_t id);
    Mob* aimedAt(const glm::dvec3& from, const glm::vec3& direction, double reach);
    std::vector<Mob*> facing(const glm::dvec3& from, const glm::vec3& direction, double reach, double leastCosine);
    bool hit(Mob& mob, float damage, const glm::dvec3& push, bool byPlayer, float stagger = 0.22f);
    void daze(std::uint32_t id, float seconds);
    enum class Fed { No, Healed, InLove, Tamed, Refused };
    Fed feed(Mob& mob, ItemId item);
    void shoot(const FlyingArrow& arrow) { arrows.push_back(arrow); }
    int remove(const std::function<bool(const Mob&)>& which);

    const std::vector<Mob>& all() const noexcept { return mobs; }
    const std::vector<FlyingArrow>& flying() const noexcept { return arrows; }
    const Mob* warden() const;
    int count(bool hostile) const;
    bool occupies(Engine::Voxel::Int3 cell) const;

    using LightQuery = std::function<BlockLight(const glm::dvec3&)>;
    void append(std::vector<Engine::Render::AvatarInstance>& out,
                const glm::dvec3& origin,
                const glm::dvec3& eyes,
                const glm::vec3& looking,
                float blend,
                float timeSeconds,
                const LightQuery& light) const;

    std::string save() const;
    void load(const std::string& text);
    void clear();
    void spawnNear(const Engine::Voxel::ChunkManager& world, const Quarry& player, const Habitat& habitat, int herds);

   private:
    struct Moment {
        float seconds;
        const Quarry& player;
        const Habitat& habitat;
        CreatureEvents& events;
        Engine::Voxel::BlockView& blocks;
    };

    void live(Mob& mob, Moment& now);
    void think(Mob& mob, Moment& now);
    void hunt(Mob& mob, Moment& now, const glm::dvec3& targetFeet, double targetHeight);
    void strike(Mob& mob, Moment& now, const glm::dvec3& targetFeet, bool targetIsPlayer);
    void loose(Mob& mob, Moment& now, const glm::dvec3& target, const glm::dvec3& targetVelocity);
    void roam(Mob& mob, Moment& now);
    bool walkPath(Mob& mob, Moment& now, float speed);
    void steer(Mob& mob, Moment& now, const glm::dvec3& towards, float speed);
    void brake(Mob& mob, float seconds);
    void lookAt(Mob& mob, const glm::dvec3& point, float seconds);
    void separate();
    void breed(Moment& now);
    void fly(Moment& now);
    void populate(const Engine::Voxel::ChunkManager& world, const Quarry& player, const Habitat& habitat);
    bool trySpawnMonster(const Engine::Voxel::ChunkManager& world, const Quarry& player, const Habitat& habitat);
    bool trySpawnHerd(const Engine::Voxel::ChunkManager& world, const Quarry& player, const Habitat& habitat, bool anywhere);
    void sampleLight(const Engine::Voxel::ChunkManager& world, const Habitat& habitat, float seconds);

    std::vector<Mob> mobs;
    std::vector<Mob> newcomers;
    std::vector<FlyingArrow> arrows;
    Dice dice;
    std::uint32_t nextId = 1;
    float populateClock = 0.0f;
    std::size_t lightCursor = 0;
};
}

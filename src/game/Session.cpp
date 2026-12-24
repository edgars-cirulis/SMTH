#include "Session.hpp"

#include "chat/Commands.hpp"
#include "engine/core/Log.hpp"
#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/Village.hpp"
#include "engine/voxel/WorldGenerator.hpp"

#include <algorithm>
#include <cmath>
#include <ctime>
#include <exception>
#include <numbers>
#include <random>
#include <stdexcept>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Voxel::BlockId;
using Engine::Voxel::floorDiv;
using Engine::Voxel::Int3;

constexpr float kTickSeconds = Player::kTickSeconds;
constexpr int kMaxTicksPerFrame = 5;
constexpr float kMaxFrameSeconds = 0.25f;
constexpr float kHoursPerDay = 24.0f;
constexpr float kMorning = 6.6f;
constexpr float kSleepSeconds = 2.6f;
constexpr float kSpawnYaw = -0.65f;
constexpr float kSpawnPitch = -0.08f;
constexpr int kReturnLoadRadius = 2;
constexpr auto kAutosaveInterval = std::chrono::seconds(5);
constexpr float kNoticeSeconds = 6.0f;
constexpr double kDeepBelow = -20.0;
constexpr double kHighAbove = 130.0;
constexpr int kStartingHerds = 6;
constexpr std::string_view kCreatureMark = "\n#creatures\n";
constexpr std::string_view kContentMark = "\n#contents\n";
constexpr std::string_view kDropMark = "\n#drops\n";

int cellOf(double value)
{
    return static_cast<int>(std::floor(value));
}

Int3 chunkOf(const glm::dvec3& position)
{
    return { floorDiv(cellOf(position.x), Engine::Voxel::ChunkSize), 0, floorDiv(cellOf(position.z), Engine::Voxel::ChunkSize) };
}

struct Sections {
    std::string game;
    std::string creatures;
    std::string contents;
    std::string drops;
};

Sections splitSections(const std::string& text)
{
    Sections sections;
    const std::size_t creatures = text.find(kCreatureMark);
    const std::size_t contents = text.find(kContentMark);
    const std::size_t drops = text.find(kDropMark);
    sections.game = text.substr(0, creatures);
    const auto between = [&text](std::size_t mark, std::size_t length, std::size_t next) {
        return mark == std::string::npos ? std::string()
                                         : text.substr(mark + length, next == std::string::npos ? next : next - mark - length);
    };
    sections.creatures = between(creatures, kCreatureMark.size(), contents);
    sections.contents = between(contents, kContentMark.size(), drops);
    sections.drops = between(drops, kDropMark.size(), std::string::npos);
    return sections;
}
}

std::string harmMessage(Harm harm)
{
    switch (harm) {
        case Harm::Fall:
            return "fell from a high place";
        case Harm::Drowning:
            return "ran out of air";
        case Harm::Hunger:
            return "starved";
        case Harm::Lava:
            return "tried to swim in lava";
        case Harm::Cactus:
            return "hugged a cactus";
        case Harm::Void:
            return "fell out of the world";
        case Harm::Zombie:
            return "was slain by a zombie";
        case Harm::Skeleton:
            return "was shot by a skeleton";
        case Harm::Spider:
            return "was bitten by a spider";
        case Harm::Wolf:
            return "was hunted down by wolves";
        case Harm::Warden:
            return "was crushed by the Crypt Warden";
        case Harm::Command:
            break;
    }
    return "left this world";
}

Session::Session(Engine::Voxel::ChunkManager& world, const std::filesystem::path& folder, const Engine::GraphicsSettings& settings)
    : weather(1, Engine::WeatherMode::Auto, settings.windStrength), world(world), storage(folder), dice(std::random_device{}())
{
    openWorld(settings);
}

Session::~Session()
{
    try {
        save(true);
    } catch (const std::exception& problem) {
        Engine::logWarning("Could not save the world on exit: {}", problem.what());
    }
    world.closeWorld();
}

void Session::openWorld(const Engine::GraphicsSettings& settings)
{
    const std::optional<Engine::Voxel::LevelData> level = storage.readLevel();
    if (!level)
        throw std::runtime_error("This world's level file could not be read.");
    if (level->generatorVersion != Engine::Voxel::kGeneratorVersion)
        throw std::runtime_error("This world was made by an older version of the game.");
    worldSeed = level->seed;

    const bool plain = level->game.empty();
    const Sections sections = splitSections(level->game);
    const SavedGame game = decodeGame(sections.game);
    rules = game.rules;
    vitals.state = game.vitals;
    inventory = game.inventory;
    home = game.home;
    day = game.day;
    wardenDefeated = game.wardenDefeated;
    statistics = game.statistics;
    journal.restore(game.goals);
    if (plain) {
        rules.name = storage.directory().filename() == "world" ? "My World" : storage.directory().filename().string();
        if (level->player) {
            for (std::size_t i = 0; i < std::min(level->player->hotbar.size(), kHotbarSize); ++i)
                inventory.slots[i] = { level->player->hotbar[i], 1, 0 };
            inventory.selected = std::min<std::size_t>(level->player->selectedSlot, kHotbarSize - 1);
        }
    }

    Engine::Voxel::OverworldConfig config;
    config.seed = worldSeed;
    config.seaLevel = seaLevelOf(rules.kind);
    config.generateCaves = rules.caves;
    config.generateVillages = rules.villages;
    config.grandCrypt = !plain;
    config.woodedSpawn = !plain;
    world.closeWorld();
    world.setStorage(&storage);
    start = world.initializeStarterWorld(config);

    const bool fresh = !level->player;
    if (level->player) {
        const Engine::Voxel::PlayerState& state = *level->player;
        const glm::dvec3 eyes{ state.x, state.y, state.z };
        world.loadAround(chunkOf(eyes), kReturnLoadRadius);
        player.spawn(eyes, state.yaw, state.pitch, state.flying && creative());
        timeOfDayHours = state.timeOfDayHours;
    } else {
        const glm::dvec3 feet = spawnPoint();
        world.updateStreaming(chunkOf(feet), kReturnLoadRadius, 0);
        player.spawn(feet + glm::dvec3(0.0, 1.62, 0.0), kSpawnYaw, kSpawnPitch);
        if (creative()) {
            constexpr std::array<BlockId, kHotbarSize> palette{ Blocks::OakPlanks, Blocks::Cobblestone, Blocks::StoneBricks,
                                                                Blocks::Glass,     Blocks::FirstStairs, Blocks::FirstSlab,
                                                                Blocks::OakDoor,   Blocks::Torch,       Blocks::Glowstone };
            for (std::size_t i = 0; i < palette.size(); ++i)
                inventory.slots[i] = { palette[i], 1, 0 };
        } else if (rules.starterKit) {
            for (const ItemStack& stack : { ItemStack{ Items::StoneAxe, 1, 0 },
                                            { Items::StonePickaxe, 1, 0 },
                                            { Items::Bread, 6, 0 },
                                            { Blocks::Torch, 12, 0 },
                                            { Blocks::OakPlanks, 24, 0 } })
                inventory.add(stack);
        }
    }
    avatar.reset(player.pose().yaw);
    player.unstick(Player::BoxQuery([this](int x, int y, int z) { return world.blockBoxes(x, y, z, Engine::Voxel::BoxKind::Collision); }));

    weather = Engine::Render::Weather(worldSeed, rules.weather ? settings.weather : Engine::WeatherMode::Clear, settings.windStrength);
    creatures.load(sections.creatures);
    containers.load(sections.contents);
    drops.load(sections.drops);
    if (config.grandCrypt && !wardenDefeated && !creatures.warden())
        creatures.spawn(MobKind::Warden, { start.throne.x + 0.5, start.throne.y, start.throne.z + 0.5 }, 0.5f * std::numbers::pi_v<float>);
    around = surroundings();
    if (fresh)
        creatures.spawnNear(world, quarry(), habitat(), kStartingHerds);
    lastSave = std::chrono::steady_clock::now();
    if (vitals.dead()) {
        deathHandled = true;
        lost = rules.hardcore;
        deathReason = "You did not make it.";
    }

    Engine::logInfo("World {} ready: seed {}, {} blocks, {} creatures", rules.name, worldSeed, start.blocks, creatures.all().size());
    if (fresh && !creative())
        notice("Welcome to " + rules.name, "Start with wood: hold the left button on a tree.", Blocks::Wood, false);
}

Player::Surroundings Session::surroundings() const
{
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    Player::Surroundings here;
    here.isSolid = [this](int x, int y, int z) { return world.isSolidBlock(x, y, z); };
    here.boxes = [this](int x, int y, int z) { return world.blockBoxes(x, y, z, Engine::Voxel::BoxKind::Collision); };
    here.climbable = [blockAt](int x, int y, int z) { return Engine::Voxel::isClimbable(blockAt(x, y, z)); };
    here.waterHeight = [blockAt](int x, int y, int z) { return Engine::Voxel::waterHeight(blockAt, x, y, z); };
    here.waterFlow = [blockAt](int x, int y, int z) { return Engine::Voxel::waterFlow(blockAt, x, y, z); };
    here.friction = [blockAt](int x, int y, int z) { return Engine::Voxel::blockDefinition(blockAt(x, y, z)).friction; };
    return here;
}

glm::dvec3 Session::spawnPoint() const
{
    return { start.spawnX + 0.5, start.spawnGroundY + 1.0, start.spawnZ + 0.5 };
}

float Session::daylight() const noexcept
{
    const float rise = std::clamp((timeOfDayHours - 5.3f) / 1.2f, 0.0f, 1.0f);
    const float set = std::clamp((19.0f - timeOfDayHours) / 1.2f, 0.0f, 1.0f);
    const float light = std::min(rise, set);
    return light * (1.0f - 0.35f * weather.state().thunder);
}

Engine::Voxel::Biome Session::biomeAt(int x, int z) const
{
    return Engine::Voxel::describeColumn(Engine::Voxel::terrainModel(world.overworldConfig()), x, z).biome;
}

int Session::surfaceAt(int x, int z) const
{
    return Engine::Voxel::sampleSurface(world.overworldConfig(), x, z).height;
}

std::optional<std::string> Session::locate(std::string_view place) const
{
    const auto spell = [](int x, int z) { return "x " + std::to_string(x) + ", z " + std::to_string(z); };
    if (place == "spawn")
        return spell(start.spawnX, start.spawnZ);
    if (place == "crypt")
        return spell(start.cryptX + start.cryptWidth / 2, start.cryptZ + start.cryptDepth / 2);
    if (place == "home")
        return home ? std::optional(spell(cellOf(home->x), cellOf(home->z))) : std::nullopt;
    if (place != "village" || !rules.villages)
        return std::nullopt;
    const Engine::Voxel::TerrainModel& terrain = Engine::Voxel::terrainModel(world.overworldConfig());
    const Int3 here{ cellOf(player.pose().position.x), 0, cellOf(player.pose().position.z) };
    for (int ring = 0; ring < 70; ++ring)
        for (int j = -ring; j <= ring; ++j)
            for (int i = -ring; i <= ring; ++i)
                if (std::max(std::abs(i), std::abs(j)) == ring &&
                    Engine::Voxel::insideVillage(terrain, here.x + i * 24, here.z + j * 24, 0))
                    return spell(here.x + i * 24, here.z + j * 24);
    return std::nullopt;
}

Habitat Session::habitat() const
{
    return { .daylight = daylight(),
             .raining = weather.state().rain > 0.3f,
             .difficulty = rules.difficulty,
             .monsters = rules.monsters,
             .animals = rules.animals,
             .biome = [this](int x, int z) { return biomeAt(x, z); } };
}

Quarry Session::quarry() const
{
    const Pose& pose = player.pose();
    return { .feet = player.feetPosition(),
             .eyes = pose.position,
             .velocity = glm::dvec3(player.velocityPerSecond()),
             .looking = pose.forward(),
             .height = player.bodyHeight(),
             .vulnerable = !creative() && !vitals.dead() && sleeping <= 0.0f,
             .grounded = player.grounded(),
             .sneaking = player.sneaking(),
             .holding = heldId() };
}

void Session::notice(std::string title, std::string text, ItemId icon, bool goal)
{
    notices.push_back({ std::move(title), std::move(text), icon, 0.0f, goal });
    if (notices.size() > 5)
        notices.pop_front();
    if (sound && goal)
        sound->beside(Engine::Audio::Cue::GoalReached, 0.8f);
}

void Session::gainExperience(int amount)
{
    if (creative() || amount <= 0)
        return;
    const int before = levelOf(vitals.state.experience).level;
    vitals.gainExperience(amount);
    const int after = levelOf(vitals.state.experience).level;
    if (after > before) {
        if (sound)
            sound->beside(Engine::Audio::Cue::LevelUp, 0.8f);
        if (after / 5 > before / 5) {
            notice("Level " + std::to_string(after), "You gained an extra heart.", Items::WardenHeart, false);
            vitals.heal(2.0f);
        }
    }
}

void Session::feat(Feat kind, int subject)
{
    if (creative())
        return;
    for (const Goal* goal : journal.note(kind, subject)) {
        notice("Goal reached: " + std::string(goal->title), "+" + std::to_string(goal->experience) + " experience", goal->icon, true);
        chat.say("Goal reached: " + std::string(goal->title), Tone::Good);
        gainExperience(goal->experience);
    }
}

void Session::give(const ItemStack& stack)
{
    ItemStack left = stack;
    const std::uint8_t added = inventory.add(left);
    left.count = static_cast<std::uint8_t>(left.count - added);
    if (!left.empty())
        throwOut(left);
    feat(Feat::Got, stack.id);
}

void Session::craft(const ItemStack& result)
{
    statistics.itemsCrafted += result.count;
    feat(Feat::Got, result.id);
}

void Session::throwOut(ItemStack stack)
{
    const Pose& pose = player.pose();
    const glm::dvec3 way(pose.forward());
    drops.toss(stack, pose.position + glm::dvec3(0.0, -0.35, 0.0) + way * 0.3, way * 5.2 + glm::dvec3(0.0, 1.4, 0.0), 1.4f);
}

OpenStation Session::takeStation()
{
    const OpenStation wanted = station;
    station = {};
    return wanted;
}

Chest& Session::chestAt(Int3 cell)
{
    return containers.chestAt(cell, [&] {
        const bool crypt = cell.x >= start.cryptX && cell.x < start.cryptX + start.cryptWidth && cell.z >= start.cryptZ &&
                           cell.z < start.cryptZ + start.cryptDepth;
        const std::uint64_t place = static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.x)) << 32 ^
                                    static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.z)) << 8 ^
                                    static_cast<std::uint64_t>(static_cast<std::uint32_t>(cell.y));
        return treasure(crypt ? Treasure::Crypt : Treasure::Village, place ^ worldSeed * 0x9e3779b97f4a7c15ull);
    });
}

bool Session::stationInReach(const OpenStation& open) const
{
    if (open.kind == Station::None || open.kind == Station::Pack)
        return !dead();
    const glm::dvec3 middle(open.cell.x + 0.5, open.cell.y + 0.5, open.cell.z + 0.5);
    if (dead() || glm::distance(player.pose().position, middle) > 7.5)
        return false;
    const BlockId id = world.getBlock(open.cell.x, open.cell.y, open.cell.z);
    switch (open.kind) {
        case Station::Table:
            return id == Blocks::CraftingTable;
        case Station::Furnace:
            return Engine::Voxel::isFurnace(id);
        case Station::Chest:
            return Engine::Voxel::blockDefinition(id).shape == Engine::Voxel::BlockShape::Chest;
        default:
            return false;
    }
}

void Session::collectSmelting(Furnace& furnace)
{
    const auto whole = static_cast<int>(furnace.experience);
    furnace.experience -= static_cast<float>(whole);
    const float rest = furnace.experience;
    furnace.experience = 0.0f;
    gainExperience(whole + (dice.chance(rest) ? 1 : 0));
}

void Session::setMode(GameMode mode)
{
    rules.mode = mode;
    if (mode == GameMode::Creative && vitals.dead())
        vitals.respawn(true);
    if (mode == GameMode::Survival)
        player.setFlying(false);
}

void Session::teleport(const glm::dvec3& feet)
{
    world.loadAround(chunkOf(feet), 1);
    const Pose pose = player.pose();
    player.spawn(feet + glm::dvec3(0.0, 1.62, 0.0), pose.yaw, pose.pitch, player.flying());
    player.unstick(Player::BoxQuery([this](int x, int y, int z) { return world.blockBoxes(x, y, z, Engine::Voxel::BoxKind::Collision); }));
}

void Session::hurtPlayer(float amount, Harm harm, const glm::dvec3& push)
{
    if ((creative() && harm != Harm::Command) || vitals.dead())
        return;
    const float taken = vitals.hurt(amount, inventory.protection(), harm);
    if (taken <= 0.0f)
        return;
    sleeping = 0.0f;
    hurtFlash = 1.0f;
    shake = 1.0f;
    if (glm::length(push) > 0.0)
        player.push(push);
    if (harm != Harm::Hunger && harm != Harm::Drowning && harm != Harm::Fall)
        inventory.wearArmor(std::max(1, static_cast<int>(amount / 4.0f)));
    if (sound)
        sound->voice(Engine::Audio::Speaker::Person, vitals.dead() ? Engine::Audio::Mood::Death : Engine::Audio::Mood::Hurt,
                     player.pose().position, 0.8f);
    if (vitals.dead())
        die();
}

void Session::die()
{
    if (deathHandled)
        return;
    deathHandled = true;
    ++statistics.deaths;
    deathReason = "You " + harmMessage(vitals.lastHarm()) + ".";
    chat.say(deathReason, Tone::Bad);
    station = {};
    if (!rules.keepInventory) {
        std::vector<ItemStack> dropped;
        for (const ItemStack& stack : inventory.slots)
            if (!stack.empty())
                dropped.push_back(stack);
        for (const ItemStack& stack : inventory.armor)
            if (!stack.empty())
                dropped.push_back(stack);
        const std::size_t selected = inventory.selected;
        inventory.clear();
        inventory.selected = selected;
        drops.scatter(dropped, player.feetPosition() + glm::dvec3(0.0, 0.8, 0.0), 1.5f);
        drops.spill(std::min(vitals.state.experience / 4, 80), player.feetPosition() + glm::dvec3(0.0, 0.8, 0.0));
    }
    lost = rules.hardcore;
}

void Session::respawn()
{
    if (!vitals.dead())
        return;
    if (lost) {
        rules.hardcore = false;
        lost = false;
        setMode(GameMode::Creative);
        deathHandled = false;
        return;
    }
    glm::dvec3 place = spawnPoint();
    if (home) {
        world.loadAround(chunkOf(*home), 1);
        const Int3 cell{ cellOf(home->x), cellOf(home->y), cellOf(home->z) };
        if (Engine::Voxel::isBed(world.getBlock(cell.x, cell.y, cell.z))) {
            place = *home + glm::dvec3(0.0, 0.6, 0.0);
        } else {
            chat.say("Your bed is gone. You return to where you first arrived.", Tone::Info);
            home.reset();
        }
    }
    vitals.respawn(rules.keepInventory);
    deathHandled = false;
    hurtFlash = 0.0f;
    teleport(place);
}

void Session::enterChat(std::string_view text)
{
    const std::size_t first = text.find_first_not_of(' ');
    if (first == std::string_view::npos)
        return;
    text = text.substr(first);
    chat.remember(text);
    if (text.starts_with('/'))
        runCommand(*this, text);
    else
        chat.say("You: " + std::string(text), Tone::Said);
}

void Session::advanceTime(float seconds)
{
    if (!rules.daylightCycle)
        return;
    timeOfDayHours += seconds * kHoursPerDay / (static_cast<float>(rules.dayMinutes) * 60.0f);
    if (timeOfDayHours >= kHoursPerDay) {
        timeOfDayHours = std::fmod(timeOfDayHours, kHoursPerDay);
        ++day;
    }
}

void Session::updateSleep(float seconds)
{
    if (sleeping <= 0.0f)
        return;
    sleeping += seconds;
    if (sleeping < kSleepSeconds)
        return;
    sleeping = 0.0f;
    if (timeOfDayHours > 12.0f)
        ++day;
    timeOfDayHours = kMorning;
    vitals.exert(6.0f);
    vitals.heal(6.0f);
    creatures.remove([](const Mob& mob) { return traitsOf(mob.kind).hostile && mob.kind != MobKind::Warden && mob.lit; });
    chat.say("Good morning! Day " + std::to_string(day) + " begins.", Tone::Info);
    feat(Feat::Slept);
}

void Session::updateWeather(const glm::dvec3& eyes, float seconds)
{
    climateAge += seconds;
    if (climateAge >= 0.25f) {
        climateAge = 0.0f;
        const Engine::Voxel::Climate climate = Engine::Voxel::terrainModel(world.overworldConfig()).climate(cellOf(eyes.x), cellOf(eyes.z));
        sampledTemperature = climate.temperature - 0.004f * std::max(0.0f, static_cast<float>(eyes.y) - 95.0f);
        sampledHumidity = climate.humidity;
        switch (Engine::Voxel::precipitationOf(Engine::Voxel::biomeOfClimate(climate))) {
            case Engine::Voxel::Precipitation::Snow:
                sampledTemperature = std::min(sampledTemperature, -0.60f);
                sampledHumidity = std::max(sampledHumidity, 0.0f);
                break;
            case Engine::Voxel::Precipitation::None:
                sampledHumidity = std::min(sampledHumidity, -0.50f);
                break;
            case Engine::Voxel::Precipitation::Rain:
                break;
        }
    }
    const float follow = 1.0f - std::exp(-seconds / 4.0f);
    airTemperature += (sampledTemperature - airTemperature) * follow;
    airHumidity += (sampledHumidity - airHumidity) * follow;
    weather.update(seconds, airTemperature, airHumidity, { eyes.x, eyes.y, eyes.z });
    cameraSky += (lightAt(eyes).sky - cameraSky) * (1.0f - std::exp(-seconds / 0.7f));
}

bool Session::playerHasGround() const
{
    const Int3 chunk = chunkOf(player.pose().position);
    return world.isColumnLoaded(chunk.x, chunk.z);
}

BlockLight Session::lightAt(const glm::dvec3& position) const
{
    using namespace Engine::Voxel;
    const std::uint8_t light = world.getLight(cellOf(position.x), cellOf(position.y), cellOf(position.z));
    if (light == kUnknownLight)
        return {};
    return { float(skyLightOf(light)) / float(MaxLight), float(blockLightOf(light)) / float(MaxLight) };
}

bool Session::eyesUnderwater(const glm::dvec3& eyes) const
{
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    const double eyeLevel = eyes.y - 1.0 / 9.0;
    const int eyeBlock = cellOf(eyeLevel);
    return static_cast<double>(eyeBlock) + Engine::Voxel::waterHeight(blockAt, cellOf(eyes.x), eyeBlock, cellOf(eyes.z)) > eyeLevel;
}

void Session::tickBody()
{
    const glm::dvec3 feet = player.feetPosition();
    const auto touches = [&](BlockId wanted, double reach) {
        for (int y = cellOf(feet.y - 0.05); y <= cellOf(feet.y + 1.2); ++y)
            for (int z = cellOf(feet.z - reach); z <= cellOf(feet.z + reach); ++z)
                for (int x = cellOf(feet.x - reach); x <= cellOf(feet.x + reach); ++x)
                    if (world.getBlock(x, y, z) == wanted)
                        return true;
        return false;
    };
    const float metres = player.horizontalSpeed() * kTickSeconds;
    statistics.distance += static_cast<double>(metres);
    if (creative())
        return;
    if (!player.flying())
        vitals.exert({ .walked = player.sprinting() || player.inWater() ? 0.0f : metres,
                       .sprinted = player.sprinting() && !player.inWater() ? metres : 0.0f,
                       .swum = player.inWater() ? metres : 0.0f,
                       .jumps = player.jumped() ? 1 : 0,
                       .sprintJump = player.sprinting() });
    if (const float impact = fallDamage(static_cast<float>(player.landedFrom())); impact > 0.0f)
        hurtPlayer(impact, Harm::Fall);
    const Vitals::Upkeep upkeep = vitals.tick(kTickSeconds, { .breathing = !player.eyesInWater(),
                                                              .touchingLava = touches(Blocks::Lava, 0.28),
                                                              .touchingCactus = touches(Blocks::Cactus, 0.34),
                                                              .difficulty = rules.difficulty });
    hurtPlayer(upkeep.damage, upkeep.cause);
    if (feet.y < Engine::Voxel::WorldMinY + 0.5 &&
        world.getBlock(cellOf(feet.x), Engine::Voxel::WorldMinY, cellOf(feet.z)) == Engine::Voxel::Air)
        hurtPlayer(4.0f, Harm::Void);
}

void Session::tickCreatures()
{
    CreatureEvents events = creatures.tick(kTickSeconds, world, quarry(), habitat());
    for (const CreatureEvents::Strike& strike : events.strikes) {
        hurtPlayer(strike.damage, strike.harm, strike.push);
        if (strike.attacker != 0)
            for (const Mob& mob : creatures.all())
                if (mob.tame)
                    if (Mob* friendly = creatures.find(mob.id))
                        friendly->prey = strike.attacker;
    }
    for (CreatureEvents::Fallen& fallen : events.fallen) {
        const glm::dvec3 middle = fallen.position + glm::dvec3(0.0, 0.5, 0.0);
        drops.scatter(fallen.loot, middle);
        drops.spill(fallen.experience, middle);
        if (fallen.byPlayer) {
            if (traitsOf(fallen.kind).hostile)
                ++statistics.monstersSlain;
            feat(Feat::Slew, static_cast<int>(fallen.kind));
        }
        if (fallen.kind == MobKind::Warden) {
            wardenDefeated = true;
            chat.say("The Crypt Warden has fallen. The crypt grows quiet.", Tone::Good);
        }
    }
    if (events.births > 0) {
        drops.spill(3, player.feetPosition() + glm::dvec3(0.0, 0.5, 0.0));
        feat(Feat::Bred);
    }
    if (events.arrowsPicked > 0 && !creative()) {
        give({ Items::Arrow, static_cast<std::uint8_t>(events.arrowsPicked), 0 });
        if (sound)
            sound->beside(Engine::Audio::Cue::Pickup, 0.5f);
    }
    if (!sound)
        return;
    for (const CreatureEvents::Call& call : events.calls)
        sound->voice(static_cast<Engine::Audio::Speaker>(call.kind), static_cast<Engine::Audio::Mood>(call.voice), call.position,
                     call.voice == Voice::Idle ? 0.55f : 0.85f, call.child ? 1.45f : 1.0f);
    for (const CreatureEvents::Bang& bang : events.bangs) {
        switch (bang.noise) {
            case CreatureEvents::Noise::Bow:
                sound->cue(Engine::Audio::Cue::BowShot, bang.position, 0.8f);
                break;
            case CreatureEvents::Noise::ArrowLands:
                sound->cue(Engine::Audio::Cue::ArrowHit, bang.position, 0.7f);
                break;
            case CreatureEvents::Noise::Slam:
                sound->cue(Engine::Audio::Cue::Slam, bang.position, 1.0f);
                if (glm::distance(bang.position, player.feetPosition()) < 12.0)
                    shake = std::max(shake, 0.7f);
                break;
            case CreatureEvents::Noise::Birth:
                sound->cue(Engine::Audio::Cue::Pickup, bang.position, 0.7f, 0.7f);
                break;
        }
    }
}

void Session::tickContainers()
{
    const auto loaded = [this](Int3 cell) {
        return world.isColumnLoaded(floorDiv(cell.x, Engine::Voxel::ChunkSize), floorDiv(cell.z, Engine::Voxel::ChunkSize));
    };
    const Containers::Changes changes = containers.tick(kTickSeconds, loaded);
    for (const auto& [cell, lit] : changes.furnaces) {
        const BlockId id = world.getBlock(cell.x, cell.y, cell.z);
        if (Engine::Voxel::isFurnace(id)) {
            const auto facing = static_cast<std::uint8_t>(Engine::Voxel::blockDefinition(id).state & 3u);
            world.setBlock(cell.x, cell.y, cell.z,
                           Engine::Voxel::withState(Blocks::Furnace, static_cast<std::uint8_t>(facing | (lit ? 4u : 0u))),
                           Engine::Voxel::ChunkManager::LightUpdate::Later);
        }
    }
    for (const Int3 cell : changes.ripened) {
        const BlockId id = world.getBlock(cell.x, cell.y, cell.z);
        if (Engine::Voxel::isWheat(id) && id != Blocks::RipeWheat) {
            world.setBlock(cell.x, cell.y, cell.z, static_cast<BlockId>(id + 1));
            if (id + 1 != Blocks::RipeWheat)
                containers.plant(cell, dice.range(60.0f, 130.0f));
        } else if (id == Blocks::Sapling) {
            const std::vector<Engine::Voxel::PlacedBlock> tree =
                world.read([&](Engine::Voxel::BlockView& blocks) { return growTree(cell, dice.next(), blocks); });
            const bool clear = std::none_of(tree.begin(), tree.end(),
                                            [this](const Engine::Voxel::PlacedBlock& block) { return player.occupies(block.cell); });
            if (tree.empty() || !clear)
                containers.plant(cell, 25.0f);
            else
                world.setBlocks(tree);
        }
    }
}

void Session::tickDiscoveries()
{
    if (timeOfDayHours > 6.0f)
        feat(Feat::Day, day);
    const glm::dvec3 feet = player.feetPosition();
    if (feet.y < kDeepBelow)
        feat(Feat::Deep);
    if (feet.y > kHighAbove && player.grounded())
        feat(Feat::High);
    const int x = cellOf(feet.x);
    const int z = cellOf(feet.z);
    if (rules.villages && Engine::Voxel::insideVillage(Engine::Voxel::terrainModel(world.overworldConfig()), x, z, 0))
        feat(Feat::Village);
    if (x > start.cryptX && x < start.cryptX + start.cryptWidth - 1 && z > start.cryptZ && z < start.cryptZ + 10 &&
        std::abs(feet.y - start.cryptFloorY - 1.0) < 6.0)
        feat(Feat::Crypt);
    if (std::none_of(inventory.armor.begin(), inventory.armor.end(), [](const ItemStack& stack) { return stack.empty(); }))
        feat(Feat::Armored);
}

void Session::tick(const Controls& controls)
{
    player.allow(creative(), creative() || vitals.canSprint());
    const bool still = dead() || sleeping > 0.0f;
    if (playerHasGround()) {
        MoveInput move = still ? MoveInput{} : controls.move;
        if (usingSeconds >= 0.0f)
            move.sprint = false;
        player.tick(move, around);
        if (!dead())
            tickBody();
    }
    for (const Int3 changed : world.takeChanges()) {
        gravity.notify(changed);
        fluids.notify(changed);
    }
    const std::function<bool(Int3)> occupied = [this](Int3 cell) { return player.occupies(cell); };
    gravity.step(world, occupied);
    if (sound && !gravity.landed().empty())
        sound->blocksLanded(gravity.landed());
    fluids.step(world);
    tickCreatures();
    tickContainers();

    Inventory* pack = dead() || creative() ? nullptr : &inventory;
    const Drops::Gathered gathered = drops.tick(kTickSeconds, world, player.feetPosition() + glm::dvec3(0.0, 0.7, 0.0), pack);
    for (const ItemStack& stack : gathered.items) {
        feat(Feat::Got, stack.id);
        const std::string_view key = itemKey(stack.id);
        if (isBlockItem(stack.id) && (key.ends_with("_log") || key == "wood" || key == "birch_wood" || key == "pine_wood"))
            feat(Feat::GotLog);
    }
    if (sound && !gathered.items.empty())
        sound->beside(Engine::Audio::Cue::Pickup, 0.45f);
    if (gathered.experience > 0) {
        gainExperience(gathered.experience);
        if (sound)
            sound->beside(Engine::Audio::Cue::Sparkle, 0.35f, 0.9f + 0.3f * dice.unit());
    }
}

void Session::updateAvatar(const Pose& eye, const glm::dvec3& feet, float seconds)
{
    const BlockLight here = lightAt(feet + glm::dvec3(0.0, 1.0, 0.0));
    const float follow = 1.0f - std::exp(-seconds / 0.12f);
    avatarLight.sky += (here.sky - avatarLight.sky) * follow;
    avatarLight.block += (here.block - avatarLight.block) * follow;
    avatar.update(seconds, { .velocity = player.velocityPerSecond(),
                             .viewYaw = eye.yaw,
                             .viewPitch = eye.pitch,
                             .grounded = player.grounded(),
                             .sneaking = player.sneaking(),
                             .flying = player.flying(),
                             .swimming = player.inWater(),
                             .swimSprinting = player.swimSprinting() });
}

void Session::update(float frameSeconds, const Controls& controls, Soundscape* soundscape)
{
    sound = soundscape;
    const float step = std::min(frameSeconds, kMaxFrameSeconds);
    statistics.playSeconds += static_cast<double>(frameSeconds);
    advanceTime(step);
    handleSlots(controls);

    if (!dead() && sleeping <= 0.0f) {
        const double lookScale = std::clamp(fovScale, 0.22f, 1.0f);
        player.look(controls.lookX * lookScale, controls.lookY * lookScale);
    }
    loading = !playerHasGround();
    accumulator = std::min(accumulator + step, kTickSeconds * static_cast<float>(kMaxTicksPerFrame));
    while (accumulator >= kTickSeconds) {
        tick(controls);
        accumulator -= kTickSeconds;
    }

    const Pose pose = player.poseAt(accumulator / kTickSeconds);
    updateSleep(step);
    act(controls, step);
    updateAvatar(pose, player.feetAt(accumulator / kTickSeconds), step);
    stride.update(step, { .horizontalSpeed = player.horizontalSpeed(),
                          .verticalSpeed = player.verticalSpeed(),
                          .grounded = player.grounded(),
                          .flying = player.flying(),
                          .inWater = player.inWater(),
                          .climbing = player.climbing() });
    if (debris.count() > 0)
        world.read([&](Engine::Voxel::BlockView& blocks) {
            debris.update(step, [&blocks](int x, int y, int z) { return Engine::Voxel::blockDefinition(blocks.get(x, y, z)).solid; });
        });
    updateWeather(pose.position, step);
    heldItem.update(step, heldId());
    labelSeconds = heldId() == labelled ? labelSeconds + step : 0.0f;
    labelled = heldId();
    const float wanted = (player.sprinting() ? 1.10f : 1.0f) * (controls.zoom ? 0.22f : 1.0f) * (1.0f - 0.16f * std::min(drawing, 1.0f));
    fovScale += (wanted - fovScale) * std::min(1.0f, 10.0f * step);
    hurtFlash = std::max(0.0f, hurtFlash - 1.8f * step);
    shake = std::max(0.0f, shake - 3.4f * step);
    chat.update(step);
    for (Notice& shown : notices)
        shown.age += step;
    while (!notices.empty() && notices.front().age > kNoticeSeconds)
        notices.pop_front();

    discoveryClock += step;
    if (discoveryClock >= 1.0f) {
        discoveryClock = 0.0f;
        tickDiscoveries();
    }

    const FrameView view{ .eye = pose, .camera = cameraPose(pose, {}), .feet = player.feetAt(accumulator / kTickSeconds) };
    submerged = eyesUnderwater(view.camera.position);
    if (sound) {
        const Hearing hearing{ .ears = view.camera, .feet = view.feet, .submerged = submerged, .sneaking = player.sneaking() };
        sound->moved(stride.events(), hearing, weather.state(), world);
        sound->update(step, hearing, weather.state(), world);
    }
    save(false);
}

void Session::updateIdle(float frameSeconds, Soundscape* soundscape)
{
    const float step = std::min(frameSeconds, kMaxFrameSeconds);
    const Pose pose = player.pose();
    updateWeather(pose.position, step);
    loading = !playerHasGround();
    if (soundscape)
        soundscape->update(step, { .ears = pose, .feet = player.feetPosition(), .submerged = submerged }, weather.state(), world);
    save(false);
}

void Session::applySettings(const Engine::GraphicsSettings& settings)
{
    weather = Engine::Render::Weather(worldSeed, rules.weather ? settings.weather : Engine::WeatherMode::Clear, settings.windStrength);
    caveCulling = settings.caveCulling;
}

Engine::Voxel::PlayerState Session::playerState() const
{
    const Pose& pose = player.pose();
    const glm::dvec3 eyes = player.standingEyes();
    Engine::Voxel::PlayerState state;
    state.x = eyes.x;
    state.y = eyes.y;
    state.z = eyes.z;
    state.yaw = std::remainder(pose.yaw, 2.0f * std::numbers::pi_v<float>);
    state.pitch = pose.pitch;
    state.flying = player.flying();
    state.selectedSlot = static_cast<std::uint8_t>(inventory.selected);
    state.timeOfDayHours = timeOfDayHours;
    return state;
}

SavedGame Session::savedGame() const
{
    SavedGame game;
    game.rules = rules;
    game.vitals = vitals.state;
    game.inventory = inventory;
    game.home = home;
    game.wardenDefeated = wardenDefeated;
    game.day = day;
    game.goals = journal.ids();
    game.statistics = statistics;
    return game;
}

void Session::writeLevel()
{
    Engine::Voxel::LevelData level;
    level.seed = worldSeed;
    level.generatorVersion = Engine::Voxel::kGeneratorVersion;
    level.lastPlayed = static_cast<std::int64_t>(std::time(nullptr));
    level.player = playerState();
    level.game = encodeGame(savedGame());
    level.game += std::string(kCreatureMark) + creatures.save();
    level.game += std::string(kContentMark) + containers.save();
    level.game += std::string(kDropMark) + drops.save();
    storage.writeLevel(level);
}

void Session::save(bool finish)
{
    if (finish) {
        columnsToSave = 0;
        world.saveModifiedColumns();
        writeLevel();
        if (!storage.flush())
            Engine::logWarning("Could not save the world: {}", storage.lastError());
        if (storage.damagedColumns() > 0)
            Engine::logWarning("{} saved chunk columns could not be read and were regenerated.", storage.damagedColumns());
        return;
    }
    if (columnsToSave > 0)
        columnsToSave = world.saveModifiedColumns(1) == 0 ? 0 : columnsToSave - 1;
    const auto now = std::chrono::steady_clock::now();
    if (now - lastSave < kAutosaveInterval)
        return;
    lastSave = now;
    columnsToSave = world.unsavedColumns();
    writeLevel();
    saveFailed = !storage.lastError().empty();
}
}

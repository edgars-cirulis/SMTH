#include "Session.hpp"

#include "engine/voxel/Village.hpp"
#include "engine/voxel/Waystones.hpp"
#include "mobs/Pathfinder.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Audio::Cue;
using Engine::Voxel::BlockId;
using Engine::Voxel::floorDiv;
using Engine::Voxel::Int3;

constexpr float kTickSeconds = Player::kTickSeconds;
constexpr double kDeepBelow = -20.0;
constexpr double kHighAbove = 130.0;
constexpr float kRegionSettles = 3.0f;
constexpr float kFirstRift = 540.0f;
constexpr float kRiftEvery = 1300.0f;
constexpr float kRiftRetry = 15.0f;
constexpr float kRiftFades = 260.0f;
constexpr double kRiftWakes = 16.0;
constexpr double kRiftForgets = 64.0;
constexpr double kStoneReach = 8.0;
constexpr double kGlimmerRange = 420.0;

int cellOf(double value)
{
    return static_cast<int>(std::floor(value));
}

std::string signedText(int value)
{
    return std::to_string(value);
}
}

void Session::announce(std::string title, std::string text, std::uint32_t color)
{
    banner = Banner{ std::move(title), std::move(text), 0.0f, color };
}

BookPage Session::takePage()
{
    const BookPage wanted = page;
    page = BookPage::None;
    return wanted;
}

void Session::practise(Skill skill, float amount)
{
    if (creative() || dead() || amount <= 0.0f)
        return;
    Practice& entry = practice[static_cast<std::size_t>(skill)];
    entry.gained = entry.age > 3.5f ? amount : entry.gained + amount;
    entry.age = 0.0f;
    const Skills::Gain gain = skills.practise(skill, amount);
    if (gain.levels == 0)
        return;
    const SkillInfo& info = skillInfo(skill);
    std::string text(info.everyLevel);
    for (int level = gain.level - gain.levels + 1; level <= gain.level; ++level) {
        const std::vector<const Perk*> unlocked = skills.unlockedAt(skill, level);
        if (unlocked.size() == 1)
            text = "New: " + std::string(unlocked.front()->name) + ". " + std::string(unlocked.front()->text);
        else if (!unlocked.empty())
            text = "Press K to choose between " + std::string(unlocked[0]->name) + " and " + std::string(unlocked[1]->name);
        if (!unlocked.empty() || level == kMostSkillLevel)
            chronicle.record(day, "Reached " + std::string(info.name) + " " + std::to_string(level));
    }
    notice(std::string(info.name) + " " + std::to_string(gain.level), text, info.icon, false);
    gainExperience(3 + gain.level);
    if (sound)
        sound->beside(Cue::LevelUp, 0.6f, 1.12f);
    feat(Feat::Skilled, gain.level);
}

void Session::choosePerk(Boon boon)
{
    if (!skills.choose(boon))
        return;
    const Perk& perk = perks()[static_cast<std::size_t>(boon)];
    notice(std::string(perk.name), std::string(perk.text), skillInfo(perk.skill).icon, false);
    chronicle.record(day, "Chose the way of " + std::string(perk.name));
    if (sound)
        sound->beside(Cue::GoalReached, 0.6f);
}

std::optional<glm::vec2> Session::onScreen(const glm::dvec3& place) const
{
    const glm::vec4 clip = lastView * glm::vec4(glm::vec3(place - lastOrigin), 1.0f);
    if (clip.w < 0.15f)
        return std::nullopt;
    return glm::vec2(0.5f + 0.5f * clip.x / clip.w, 0.5f + 0.5f * clip.y / clip.w);
}

std::string Session::promptFor() const
{
    if (!target || dead() || threatened)
        return {};
    const BlockId id = world.getBlock(target->block.x, target->block.y, target->block.z);
    if (const std::optional<Int3> heart = waystoneAt(target->block))
        return chronicle.attuned(*heart) ? "Travel by waystone" : "Touch the waystone";
    if (id == Blocks::CraftingTable)
        return "Craft";
    if (Engine::Voxel::isFurnace(id))
        return "Use the furnace";
    if (Engine::Voxel::isBed(id))
        return night() ? "Sleep" : "Rest here at night";
    if (id == Blocks::RipeWheat)
        return "Harvest";
    if (id == Blocks::Bush && !isBlockItem(heldId()))
        return "Pick berries";
    if (Engine::Voxel::blockDefinition(id).shape == Engine::Voxel::BlockShape::Chest)
        return "Open";
    return {};
}

std::optional<std::string> Session::locate(std::string_view place) const
{
    const auto spell = [](int x, int z) { return "x " + signedText(x) + ", z " + signedText(z); };
    if (place == "spawn")
        return spell(start.spawnX, start.spawnZ);
    if (place == "crypt")
        return spell(start.cryptX + start.cryptWidth / 2, start.cryptZ + start.cryptDepth / 2);
    if (place == "home")
        return home ? std::optional(spell(cellOf(home->x), cellOf(home->z))) : std::nullopt;
    if (place == "waystone") {
        for (const Landmark& mark : landmarks)
            if (mark.kind == Landmark::Kind::Glimmer)
                return spell(cellOf(mark.place.x), cellOf(mark.place.z));
        return std::nullopt;
    }
    if (place != "village" || !rules.villages)
        return std::nullopt;
    const Engine::Voxel::TerrainModel& terrain = Engine::Voxel::terrainModel(world.overworldConfig());
    const Int3 from{ cellOf(player.pose().position.x), 0, cellOf(player.pose().position.z) };
    for (int ring = 0; ring < 70; ++ring)
        for (int j = -ring; j <= ring; ++j)
            for (int i = -ring; i <= ring; ++i)
                if (std::max(std::abs(i), std::abs(j)) == ring &&
                    Engine::Voxel::insideVillage(terrain, from.x + i * 24, from.z + j * 24, 0))
                    return spell(from.x + i * 24, from.z + j * 24);
    return std::nullopt;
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
    if (rules.villages && Engine::Voxel::insideVillage(Engine::Voxel::terrainModel(world.overworldConfig()), x, z, 0)) {
        const auto region =
            static_cast<std::uint32_t>(Engine::Voxel::villageRegionOf(x) * 7919 + Engine::Voxel::villageRegionOf(z)) | 0x80000000u;
        if (chronicle.discover(region, "A village")) {
            announce("A village", "Smoke, voices, and a well with clean water", 0xffd98a);
            practise(Skill::Exploration, 22.0f);
            chronicle.record(day, "Found a village");
        }
        feat(Feat::Village);
    }
    if (x > start.cryptX && x < start.cryptX + start.cryptWidth - 1 && z > start.cryptZ && z < start.cryptZ + 10 &&
        std::abs(feet.y - start.cryptFloorY - 1.0) < 6.0) {
        if (!chronicle.cryptSeen) {
            chronicle.cryptSeen = true;
            announce("The Cold Crypt", "Something in there is still keeping its oath", 0x46d2f2);
            practise(Skill::Exploration, 25.0f);
            chronicle.record(day, "Went down into the Cold Crypt");
        }
        feat(Feat::Crypt);
    }
    if (std::none_of(inventory.armor.begin(), inventory.armor.end(), [](const ItemStack& stack) { return stack.empty(); }))
        feat(Feat::Armored);
    tickRegions();
    refreshLandmarks();
}

void Session::tickRegions()
{
    const glm::dvec3 feet = player.feetPosition();
    const int x = cellOf(feet.x);
    const int z = cellOf(feet.z);
    if (dead() || feet.y < surfaceAt(x, z) - 12.0)
        return;
    Region region = regionAt(worldSeed, biomeAt(x, z), x, z);
    if (region.id != candidate.id) {
        candidate = std::move(region);
        regionSeconds = 0.0f;
        return;
    }
    regionSeconds += 1.0f;
    if (regionSeconds < kRegionSettles || candidate.id == land.id)
        return;
    land = candidate;
    if (!chronicle.discover(land.id, land.name))
        return;
    announce(land.name, land.kind + " discovered", 0xf3b53f);
    practise(Skill::Exploration, 14.0f);
    chronicle.record(day, "Discovered " + land.name);
    feat(Feat::Wandered, static_cast<int>(chronicle.regions().size()));
    if (sound)
        sound->beside(Cue::Chime, 0.35f, 1.25f);
}

void Session::refreshLandmarks()
{
    using Kind = Landmark::Kind;
    landmarks.clear();
    if (home)
        landmarks.push_back({ Kind::Home, *home, "Home" });
    for (const FoundStone& stone : chronicle.stones())
        landmarks.push_back({ Kind::Stone, { stone.heart.x + 0.5, stone.heart.y, stone.heart.z + 0.5 }, stone.name });
    if (chronicle.cryptSeen && !wardenDefeated)
        landmarks.push_back(
            { Kind::Crypt, { start.cryptX + 0.5 * start.cryptWidth, start.cryptFloorY, start.cryptZ + 0.5 * start.cryptDepth }, "Crypt" });
    if (rift.open())
        landmarks.push_back({ Kind::Rift, rift.place, "Rift" });

    const Engine::Voxel::OverworldConfig& config = world.overworldConfig();
    const Engine::Voxel::TerrainModel& terrain = Engine::Voxel::terrainModel(config);
    const glm::dvec3 feet = player.feetPosition();
    const int x = cellOf(feet.x);
    const int z = cellOf(feet.z);
    if (config.waystones) {
        std::optional<Engine::Voxel::WaystoneSite> best;
        double nearest = kGlimmerRange;
        const auto offer = [&](const Engine::Voxel::WaystoneSite& site) {
            const double away = std::hypot(site.x - feet.x, site.z - feet.z);
            if (away < nearest && !chronicle.attuned(site.heart())) {
                nearest = away;
                best = site;
            }
        };
        if (config.firstWaystone)
            offer({ config.firstWaystone->x, config.firstWaystone->z, config.firstWaystone->groundY, 0 });
        for (int j = -1; j <= 1; ++j)
            for (int i = -1; i <= 1; ++i)
                if (const auto site = Engine::Voxel::waystoneIn(config, terrain, Engine::Voxel::waystoneRegionOf(x) + i,
                                                                Engine::Voxel::waystoneRegionOf(z) + j))
                    offer(*site);
        if (best)
            landmarks.push_back({ Kind::Glimmer, { best->x + 0.5, best->groundY + 3.0, best->z + 0.5 }, "Something glows" });
    }
    if (rules.villages) {
        double nearest = 260.0;
        std::optional<Landmark> village;
        for (int j = -1; j <= 1; ++j) {
            for (int i = -1; i <= 1; ++i) {
                const auto plan =
                    Engine::Voxel::villagePlan(terrain, Engine::Voxel::villageRegionOf(x) + i, Engine::Voxel::villageRegionOf(z) + j);
                const double away = plan->exists ? std::hypot(plan->centerX - feet.x, plan->centerZ - feet.z) : 1.0e9;
                if (away < nearest) {
                    nearest = away;
                    village = Landmark{ Kind::Village, { plan->centerX + 0.5, plan->groundY, plan->centerZ + 0.5 }, "Village" };
                }
            }
        }
        if (village)
            landmarks.push_back(*village);
    }
}

std::optional<Int3> Session::waystoneAt(Int3 cell) const
{
    for (const int step : { 0, 1, 2, -1 })
        if (world.getBlock(cell.x, cell.y + step, cell.z) == Blocks::Waystone)
            return Int3{ cell.x, cell.y + step, cell.z };
    return std::nullopt;
}

void Session::touchWaystone(Int3 cell)
{
    const std::string name = waystoneName(worldSeed, cell.x, cell.z);
    if (!chronicle.attune(cell, name)) {
        page = BookPage::Travel;
        return;
    }
    vitals.heal(vitals.maxHealth());
    fighter.refresh(Fighter::kFullStamina);
    if (sound)
        sound->beside(Cue::Chime, 0.9f);
    chronicle.record(day, "Touched the waystone of " + name);
    announce("Waystone of " + name, "It knows your name now", 0x46d2f2);
    practise(Skill::Exploration, 30.0f);
    gainExperience(12);
    feat(Feat::Waystone);
    refreshLandmarks();
    if (chronicle.readNext())
        page = BookPage::Story;
}

bool Session::mayTravel() const
{
    if (dead() || threatened)
        return false;
    if (creative() || skills.has(Boon::FarTraveller))
        return true;
    const glm::dvec3 feet = player.feetPosition();
    return std::any_of(chronicle.stones().begin(), chronicle.stones().end(), [&](const FoundStone& stone) {
        return glm::distance(feet, glm::dvec3(stone.heart.x + 0.5, stone.heart.y, stone.heart.z + 0.5)) < kStoneReach;
    });
}

bool Session::travel(std::size_t stone)
{
    if (stone >= chronicle.stones().size() || !mayTravel())
        return false;
    const FoundStone& goal = chronicle.stones()[stone];
    teleport({ goal.heart.x + 3.5, goal.heart.y - 2.0, goal.heart.z + 0.5 });
    vitals.exert(6.0f);
    announce("Waystone of " + goal.name, "You arrive with the taste of lightning", 0x46d2f2);
    if (sound)
        sound->beside(Cue::Warp, 0.9f);
    return true;
}

std::optional<glm::dvec3> Session::standingNear(const glm::dvec3& middle, double least, double most, int height)
{
    for (int attempt = 0; attempt < 28; ++attempt) {
        const float angle = dice.range(0.0f, 2.0f * std::numbers::pi_v<float>);
        const auto away = static_cast<double>(dice.range(static_cast<float>(least), static_cast<float>(most)));
        const int x = cellOf(middle.x + away * std::cos(angle));
        const int z = cellOf(middle.z + away * std::sin(angle));
        const int top = cellOf(middle.y) + 9;
        const std::optional<Int3> spot = world.read([&](Engine::Voxel::BlockView& blocks) -> std::optional<Int3> {
            if (!blocks.columnLoaded(floorDiv(x, Engine::Voxel::ChunkSize), floorDiv(z, Engine::Voxel::ChunkSize)))
                return std::nullopt;
            for (int y = top; y > top - 20; --y)
                if (standable({ x, y, z }, height, blocks) && Engine::Voxel::blockDefinition(blocks.get(x, y - 1, z)).solid)
                    return Int3{ x, y, z };
            return std::nullopt;
        });
        if (spot)
            return glm::dvec3(spot->x + 0.5, spot->y, spot->z + 0.5);
    }
    return std::nullopt;
}

bool Session::openRift(bool nearby)
{
    if (rift.open())
        return false;
    const std::optional<glm::dvec3> place = standingNear(player.feetPosition(), nearby ? 9.0 : 24.0, nearby ? 14.0 : 38.0, 4);
    if (!place || lightAt(*place + glm::dvec3(0.0, 2.0, 0.0)).sky < 0.8f)
        return false;
    rift = Rift{ .stage = Rift::Stage::Waiting, .place = *place };
    strayed = 0.0f;
    chronicle.riftClock = 0.0f;
    announce("A rift has opened", "Follow the mark on your compass, and bring a weapon", 0xc77bff);
    chat.say("The air tears open somewhere close.", Tone::Bad);
    if (sound)
        sound->cue(Cue::Warp, rift.place, 1.0f, 0.6f);
    refreshLandmarks();
    return true;
}

void Session::spawnWave()
{
    const auto toughness = static_cast<int>(rules.difficulty) - 2 + std::min(chronicle.riftsClosed, 4) / 2;
    const auto call = [&](MobKind kind, bool champion) {
        if (const std::optional<glm::dvec3> spot = standingNear(rift.place, 1.5, 5.0, 2))
            creatures.summon(kind, *spot, champion);
    };
    const bool last = rift.wave == rift.waves;
    const int count = std::max(1, last ? toughness : 1 + rift.wave + toughness);
    for (int i = 0; i < count; ++i)
        call(i % 2 == 0 ? MobKind::Zombie : (rift.wave % 2 == 0 ? MobKind::Skeleton : MobKind::Spider), false);
    if (last) {
        call(chronicle.riftsClosed % 2 == 0 ? MobKind::Zombie : MobKind::Skeleton, true);
        announce("The last of them", "A champion steps through", 0xc77bff);
    }
    if (sound)
        sound->cue(Cue::Warp, rift.place, 0.9f, 0.75f);
}

void Session::closeRift()
{
    rift.stage = Rift::Stage::Collapsing;
    rift.pause = 1.4f;
    ++chronicle.riftsClosed;
    constexpr std::array<ItemId, 8> gifts{ Items::IronSword,  Items::IronDagger, Items::IronGreatsword, Items::Bow,
                                           Items::IronShield, Items::IronHelmet, Items::IronAxe,        Items::IronChestplate };
    ItemStack gift{ gifts[dice.next() % gifts.size()], 1, 0 };
    const float luck = dice.unit() - 0.03f * static_cast<float>(std::min(chronicle.riftsClosed, 10));
    gift.quality = luck < 0.05f ? Quality::Masterwork : (luck < 0.40f ? Quality::Superior : Quality::Fine);
    const glm::dvec3 middle = rift.place + glm::dvec3(0.0, 1.0, 0.0);
    drops.scatter({ gift,
                    { Items::AetherShard, static_cast<std::uint8_t>(dice.between(2, 4)), 0 },
                    { Items::GoldIngot, static_cast<std::uint8_t>(dice.between(2, 3)), 0 } },
                  middle);
    drops.spill(30, middle);
    announce("The rift is closed", "The sky holds. For now.", 0x7ed957);
    practise(Skill::Exploration, 35.0f);
    chronicle.record(day, "Closed a rift");
    feat(Feat::RiftClosed);
    if (sound) {
        sound->cue(Cue::ThunderCrack, rift.place, 0.5f, 1.3f);
        sound->beside(Cue::GoalReached, 0.6f);
    }
    shake = std::max(shake, 0.6f);
}

void Session::tickRift()
{
    using Stage = Rift::Stage;
    const bool wanted = !creative() && rules.monsters && rules.difficulty != Difficulty::Peaceful && !dead();
    rift.age += kTickSeconds;
    if (!rift.open()) {
        if (!wanted)
            return;
        chronicle.riftClock += kTickSeconds;
        const float due = chronicle.riftsClosed == 0 ? kFirstRift : kRiftEvery;
        if (chronicle.riftClock < due || lightAt(player.pose().position).sky < 0.6f || sleeping > 0.0f)
            return;
        if (!openRift(false))
            chronicle.riftClock = due - kRiftRetry;
        return;
    }
    riftHum -= kTickSeconds;
    if (riftHum <= 0.0f && rift.stage != Stage::Collapsing) {
        riftHum = 2.6f;
        if (sound)
            sound->cue(Cue::RiftHum, rift.place + glm::dvec3(0.0, 2.0, 0.0), 0.9f, rift.dangerous() ? 1.25f : 1.0f);
    }
    const double away = glm::distance(player.feetPosition(), rift.place);
    rift.left = creatures.summonedLeft();
    switch (rift.stage) {
        case Stage::Waiting:
            if (away < kRiftWakes && !dead()) {
                rift.stage = Stage::Fighting;
                rift.pause = 1.2f;
                announce("Stand your ground", "Send back everything that steps out", 0xc77bff);
            } else if (rift.age > kRiftFades) {
                rift.stage = Stage::Collapsing;
                rift.pause = 1.4f;
                chat.say("The rift fades before you reach it.", Tone::Quiet);
            }
            break;
        case Stage::Fighting:
            strayed = away > kRiftForgets || dead() ? strayed + kTickSeconds : 0.0f;
            if (strayed > 20.0f) {
                creatures.remove([](const Mob& mob) { return mob.summoned; });
                rift.stage = Stage::Collapsing;
                rift.pause = 1.4f;
                chat.say("The rift closes behind you, unanswered.", Tone::Quiet);
                break;
            }
            if (rift.left > 0)
                break;
            rift.pause -= kTickSeconds;
            if (rift.pause > 0.0f)
                break;
            if (rift.wave == rift.waves) {
                closeRift();
                break;
            }
            ++rift.wave;
            rift.pause = 2.4f;
            spawnWave();
            break;
        case Stage::Collapsing:
            rift.pause -= kTickSeconds;
            if (rift.pause <= 0.0f) {
                rift = {};
                refreshLandmarks();
            }
            break;
        case Stage::Closed:
            break;
    }
}

float Session::cropSeconds(float low, float high)
{
    const float care = 1.0f - 0.01f * static_cast<float>(skills.level(Skill::Farming));
    return dice.range(low, high) * care * (skills.has(Boon::GreenHands) ? 0.67f : 1.0f);
}

void Session::harvested(Int3 cell)
{
    feat(Feat::Harvested);
    practise(Skill::Farming, 4.0f);
    if (skills.has(Boon::FullBaskets) && !creative())
        drops.scatter({ { Items::WheatGrain, 1, 0 } }, { cell.x + 0.5, cell.y + 0.5, cell.z + 0.5 });
}

std::vector<Engine::Voxel::PlacedBlock> Session::connected(Int3 from, BlockId id, std::size_t most, bool upwards) const
{
    std::vector<Engine::Voxel::PlacedBlock> found{ { from, Engine::Voxel::Air } };
    world.read([&](Engine::Voxel::BlockView& blocks) {
        for (std::size_t i = 0; i < found.size() && found.size() < most; ++i) {
            const Int3 at = found[i].cell;
            for (int y = upwards ? 0 : -1; y <= 1; ++y) {
                for (int z = -1; z <= 1; ++z) {
                    for (int x = -1; x <= 1; ++x) {
                        const Int3 next{ at.x + x, at.y + y, at.z + z };
                        const auto same = [next](const Engine::Voxel::PlacedBlock& block) { return block.cell == next; };
                        if (found.size() < most && blocks.get(next.x, next.y, next.z) == id &&
                            std::none_of(found.begin(), found.end(), same))
                            found.push_back({ next, Engine::Voxel::Air });
                    }
                }
            }
        }
    });
    found.erase(found.begin());
    return found;
}

void Session::mined(Int3 cell, BlockId id, ItemId tool, float needed)
{
    const ToolKind kind = itemDefinition(tool).tool;
    const bool ore = Engine::Voxel::blockDefinition(id).name.ends_with("_ore");
    const bool log = strippedLog(id) != Engine::Voxel::Air;
    const glm::dvec3 middle(cell.x + 0.5, cell.y + 0.5, cell.z + 0.5);
    const auto bringDown = [&](const std::vector<Engine::Voxel::PlacedBlock>& more) {
        if (!more.empty() && applyEdit(more, lightAt(middle), true)) {
            statistics.blocksMined += static_cast<std::int64_t>(more.size());
            inventory.wearHand(1 + static_cast<int>(more.size()) / 3);
        }
    };
    if (kind == ToolKind::Pickaxe && needed > 0.0f && toughnessOf(id).tool == ToolKind::Pickaxe && harvests(toughnessOf(id), tool)) {
        practise(Skill::Mining, ore ? 7.0f : 0.8f);
        if (!ore)
            return;
        const float chance = skills.has(Boon::Prospector) ? 0.5f : (skills.has(Boon::KeenEye) ? 0.25f : 0.0f);
        const Loot extra = lootOf(id, tool, dice.next());
        if (dice.chance(chance) && !extra.items.empty())
            drops.scatter({ { extra.items.front().id, 1, 0 } }, middle);
        if (skills.has(Boon::VeinSense) && !player.sneaking())
            bringDown(connected(cell, id, 24, false));
        return;
    }
    if (!log)
        return;
    practise(Skill::Woodcraft, 3.0f);
    if (kind == ToolKind::Axe && skills.has(Boon::Timber) && !player.sneaking())
        bringDown(connected(cell, id, 40, true));
}
}

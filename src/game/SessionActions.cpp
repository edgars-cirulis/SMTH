#include "Session.hpp"

#include "engine/voxel/BlockPlacement.hpp"
#include "engine/voxel/BlockShapes.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using namespace Engine::Voxel;

constexpr double kCreativeReach = 6.0;
constexpr double kSurvivalReach = 4.6;
constexpr double kHitReach = 3.4;
constexpr float kRepeatDelaySeconds = 0.30f;
constexpr float kRepeatIntervalSeconds = 0.18f;
constexpr float kSurvivalPlaceSeconds = 0.22f;
constexpr float kChipSeconds = 0.22f;
constexpr float kEatSeconds = 1.4f;
constexpr float kRecallSeconds = 2.2f;
constexpr float kDrawSeconds = 1.0f;
constexpr float kSwingRest = 0.42f;
constexpr double kArrowSpeed = 34.0;

glm::dvec3 centreOf(Int3 cell)
{
    return { cell.x + 0.5, cell.y + 0.5, cell.z + 0.5 };
}

bool secondHalf(const BlockDefinition& block)
{
    if (block.shape == BlockShape::Door)
        return (block.state & 16u) != 0;
    return block.shape == BlockShape::Bed && (block.state & 4u) != 0;
}
}

void Session::handleSlots(const Controls& controls)
{
    if (controls.slot)
        inventory.selected = *controls.slot;
    if (controls.scroll != 0) {
        const int slots = static_cast<int>(kHotbarSize);
        inventory.selected = static_cast<std::size_t>(((static_cast<int>(inventory.selected) - controls.scroll) % slots + slots) % slots);
    }
    if ((controls.dropOne || controls.dropAll) && !dead() && !inventory.hand().empty()) {
        ItemStack thrown = inventory.hand();
        if (!controls.dropAll)
            thrown.count = 1;
        ItemStack& hand = inventory.hand();
        if (!creative()) {
            hand.count = static_cast<std::uint8_t>(hand.count - thrown.count);
            if (hand.count == 0)
                hand = {};
        }
        throwOut(thrown);
        avatar.swing();
    }
}

std::optional<RayHit> Session::findTarget(const Pose& pose) const
{
    const glm::dvec3 direction{ pose.forward() };
    return world.read([&](BlockView& blocks) {
        return raycastBoxes({ pose.position.x, pose.position.y, pose.position.z }, { direction.x, direction.y, direction.z },
                            creative() ? kCreativeReach : kSurvivalReach,
                            [&blocks](int x, int y, int z) { return blocks.boxes(x, y, z, BoxKind::Selection); });
    });
}

void Session::act(const Controls& controls, float seconds)
{
    attackCooldown = std::max(0.0f, attackCooldown - seconds);
    breakCooldown -= seconds;
    placeCooldown -= seconds;
    target.reset();
    aimedMob = 0;
    if (loading || dead() || sleeping > 0.0f) {
        breaking = 0.0f;
        breakingCell.reset();
        usingSeconds = -1.0f;
        drawing = 0.0f;
        return;
    }
    if (creative())
        stepThroughHistory(controls);

    const Pose& pose = player.pose();
    target = findTarget(pose);
    const double wall = target ? glm::distance(pose.position, glm::dvec3(target->point[0], target->point[1], target->point[2]))
                               : (creative() ? kCreativeReach : kSurvivalReach);
    Mob* mob = creatures.aimedAt(pose.position, pose.forward(), std::min(wall, creative() ? kCreativeReach : kHitReach));
    aimedMob = mob ? mob->id : 0;

    if (controls.middleClicked && target)
        pickBlock(*target);

    if (mob && controls.primaryClicked) {
        attack(*mob);
        breaking = 0.0f;
        breakingCell.reset();
    } else if (!mob) {
        mine(controls, seconds);
        if (controls.primaryClicked && !target)
            avatar.swing();
    }

    if (controls.secondaryClicked && usingSeconds < 0.0f) {
        if (mob && useMob(*mob)) {
            avatar.swing();
            placeCooldown = kRepeatDelaySeconds;
            return;
        }
        if (target && !player.sneaking() && useBlock(*target)) {
            avatar.swing();
            placeCooldown = kRepeatDelaySeconds;
            return;
        }
        if (target && useItemOnBlock(*target)) {
            avatar.swing();
            placeCooldown = kRepeatDelaySeconds;
            return;
        }
    }
    if (target && isBlockItem(heldId()) && (controls.secondaryClicked || (controls.secondaryHeld && placeCooldown <= 0.0f)) &&
        placeBlock(*target, controls.secondaryClicked)) {
        avatar.swing();
        target = findTarget(pose);
    }
    useHeld(controls, seconds);
}

void Session::attack(Mob& mob)
{
    if (attackCooldown > 0.0f)
        return;
    avatar.swing();
    const ItemDefinition& tool = itemDefinition(heldId());
    const bool weapon = tool.tool != ToolKind::None && tool.tool != ToolKind::Bow;
    float damage = weapon ? tool.damage : 1.0f;
    const bool critical = player.verticalSpeed() < -0.5f && !player.grounded() && !player.inWater() && !player.climbing();
    if (critical)
        damage *= 1.5f;
    if (creative())
        damage = std::max(damage, 8.0f);
    attackCooldown = kSwingRest;
    const glm::dvec3 way(std::cos(player.pose().yaw), 0.0, std::sin(player.pose().yaw));
    const double strength = player.sprinting() ? 8.5 : 5.0;
    if (!creatures.hit(mob, damage, way * strength + glm::dvec3(0.0, 4.2, 0.0), true))
        return;
    if (sound)
        sound->cue(Engine::Audio::Cue::Punch, mob.body.position + glm::dvec3(0.0, 0.6, 0.0), critical ? 1.0f : 0.7f,
                   critical ? 1.25f : 1.0f);
    if (critical || !mob.alive())
        debris.burst(
            { static_cast<int>(std::floor(mob.body.position.x)), static_cast<int>(std::floor(mob.body.position.y + 0.5)),
              static_cast<int>(std::floor(mob.body.position.z)) },
            mob.kind == MobKind::Skeleton || mob.kind == MobKind::Warden ? BlockId{ Blocks::Calcite } : BlockId{ Blocks::RedSand },
            [] {
                BoxList small;
                small.add(5, 5, 5, 11, 11, 11);
                return small;
            }(),
            lightAt(mob.body.position + glm::dvec3(0.0, 0.5, 0.0)));
    if (!creative()) {
        vitals.exert(0.1f);
        if (weapon && inventory.wearHand(tool.tool == ToolKind::Sword ? 1 : 2) && sound)
            sound->beside(Engine::Audio::Cue::ToolBreak, 0.8f);
    }
    for (const Mob& other : creatures.all())
        if (other.tame && other.id != mob.id && !mob.tame)
            if (Mob* friendly = creatures.find(other.id))
                friendly->prey = mob.id;
}

void Session::useOneHeld()
{
    if (creative())
        return;
    ItemStack& hand = inventory.hand();
    if (!hand.empty() && --hand.count == 0)
        hand = {};
}

bool Session::useMob(Mob& mob)
{
    const std::string name(traitsOf(mob.kind).name);
    switch (creatures.feed(mob, heldId())) {
        case Creatures::Fed::No:
            return false;
        case Creatures::Fed::Refused:
            chat.say("The wolf sniffs the bone and is not sure about you yet.", Tone::Quiet);
            break;
        case Creatures::Fed::Tamed:
            chat.say("The wolf trusts you now. It will follow and protect you.", Tone::Good);
            feat(Feat::Tamed);
            break;
        case Creatures::Fed::InLove:
        case Creatures::Fed::Healed:
            break;
    }
    useOneHeld();
    if (sound)
        sound->cue(Engine::Audio::Cue::Bite, mob.body.position, 0.8f, 0.85f);
    return true;
}

bool Session::useBlock(const RayHit& hit)
{
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    const BlockId id = blockAt(hit.block.x, hit.block.y, hit.block.z);
    if (id == Blocks::CraftingTable) {
        station = { Station::Table, hit.block };
        return true;
    }
    if (isFurnace(id)) {
        station = { Station::Furnace, hit.block };
        return true;
    }
    if (blockDefinition(id).shape == BlockShape::Chest) {
        station = { Station::Chest, hit.block };
        return true;
    }
    if (isBed(id)) {
        sleepIn(hit.block);
        return true;
    }
    if (id == Blocks::Bush && !isBlockItem(heldId())) {
        world.setBlock(hit.block.x, hit.block.y, hit.block.z, Air);
        drops.scatter({ { Items::Berries, static_cast<std::uint8_t>(dice.between(1, 3)), 0 } }, centreOf(hit.block));
        if (sound)
            sound->chip(id, centreOf(hit.block));
        return true;
    }
    if (id == Blocks::RipeWheat) {
        world.setBlock(hit.block.x, hit.block.y, hit.block.z, Blocks::Wheat);
        containers.plant(hit.block, dice.range(60.0f, 130.0f));
        drops.scatter({ { Items::WheatGrain, static_cast<std::uint8_t>(dice.between(1, 2)), 0 },
                        { Items::Seeds, static_cast<std::uint8_t>(dice.between(0, 1)), 0 } },
                      centreOf(hit.block));
        feat(Feat::Harvested);
        if (sound)
            sound->chip(id, centreOf(hit.block));
        return true;
    }
    if (!isInteractive(id))
        return false;
    const std::vector<PlacedBlock> changes = toggleInteractive(hit.block, blockAt);
    EditHistory::Changes moved;
    if (changes.empty() || !world.setBlocks(changes, ChunkManager::LightUpdate::Now, &moved))
        return false;
    showChanges(moved, lightAt(centreOf(hit.block)));
    return true;
}

void Session::sleepIn(Int3 cell)
{
    const BlockDefinition& bed = blockDefinition(world.getBlock(cell.x, cell.y, cell.z));
    const bool head = (bed.state & 4u) != 0;
    const std::uint8_t facing = bed.state & 3u;
    const Int3 foot = head ? Int3{ cell.x - kFacingX[facing], cell.y, cell.z - kFacingZ[facing] } : cell;
    const glm::dvec3 place(foot.x + 0.5, foot.y, foot.z + 0.5);
    if (!home || glm::distance(*home, place) > 0.5) {
        home = place;
        chat.say("You will return to this bed.", Tone::Info);
    }
    if (creative())
        return;
    if (!night() && weather.state().thunder < 0.5f) {
        chat.say("You can only sleep at night or during a thunderstorm.", Tone::Quiet);
        return;
    }
    const bool watched = std::any_of(creatures.all().begin(), creatures.all().end(), [&](const Mob& mob) {
        return mob.alive() && traitsOf(mob.kind).hostile && glm::distance(mob.body.position, player.feetPosition()) < 8.0;
    });
    if (watched) {
        chat.say("You cannot rest now, there are monsters nearby.", Tone::Bad);
        return;
    }
    sleeping = 0.01f;
}

bool Session::useItemOnBlock(const RayHit& hit)
{
    const ItemDefinition& item = itemDefinition(heldId());
    const BlockId id = world.getBlock(hit.block.x, hit.block.y, hit.block.z);
    const BlockLight light = lightAt(centreOf(hit.block) + glm::dvec3(hit.normal.x, hit.normal.y, hit.normal.z));
    const auto change = [&](PlacedBlock block) {
        EditHistory::Changes changes;
        if (!world.setBlocks({ &block, 1 }, ChunkManager::LightUpdate::Now, &changes))
            return false;
        if (sound)
            sound->blocksChanged(changes);
        for (const BlockChange& changed : changes)
            if (changed.after == Air)
                debris.burst(changed.cell, changed.before, shapeBoxes(changed.before, BoxKind::Visual), light);
        return true;
    };
    const auto wear = [&] {
        if (!creative() && inventory.wearHand() && sound)
            sound->beside(Engine::Audio::Cue::ToolBreak, 0.8f);
    };
    if (item.tool == ToolKind::Hoe && hit.normal.y > 0) {
        const bool soil =
            id == Blocks::Dirt || id == Blocks::Grass || id == Blocks::DryGrass || id == Blocks::CoarseDirt || id == Blocks::Podzol;
        const BlockId above = world.getBlock(hit.block.x, hit.block.y + 1, hit.block.z);
        if (!soil || above != Air)
            return false;
        bool wet = false;
        for (int z = -4; z <= 4 && !wet; ++z)
            for (int x = -4; x <= 4 && !wet; ++x)
                for (int y = 0; y <= 1 && !wet; ++y)
                    wet = isWater(world.getBlock(hit.block.x + x, hit.block.y + y, hit.block.z + z));
        if (!change({ hit.block, withState(Blocks::Farmland, wet ? 1 : 0) }))
            return false;
        wear();
        return true;
    }
    if (item.tool == ToolKind::Axe) {
        const BlockId stripped = strippedLog(id);
        if (stripped == Air || !change({ hit.block, stripped }))
            return false;
        wear();
        return true;
    }
    if (heldId() == Items::Seeds && isFarmland(id) && hit.normal.y > 0 &&
        world.getBlock(hit.block.x, hit.block.y + 1, hit.block.z) == Air) {
        const Int3 above{ hit.block.x, hit.block.y + 1, hit.block.z };
        if (!change({ above, Blocks::Wheat }))
            return false;
        const bool wet = blockDefinition(id).state == 1;
        containers.plant(above, dice.range(70.0f, 140.0f) * (wet ? 1.0f : 2.2f));
        useOneHeld();
        return true;
    }
    if (item.armor != ArmorSlot::None) {
        std::swap(inventory.hand(), inventory.armor[static_cast<std::size_t>(item.armor)]);
        return true;
    }
    return false;
}

bool Session::placeBlock(const RayHit& hit, bool clicked)
{
    if (!clicked && !creative() && placeCooldown > 0.0f)
        return false;
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    const PlacementRequest request{ static_cast<BlockId>(heldId()), hit.block, hit.normal, hit.point, player.pose().yaw };
    const std::optional<PlacementResult> plan = planPlacement(request, blockAt);
    if (!plan)
        return false;
    placeCooldown = clicked ? kRepeatDelaySeconds : (creative() ? kRepeatIntervalSeconds : kSurvivalPlaceSeconds);
    if (!std::ranges::all_of(*plan, [this](const PlacedBlock& block) { return leavesRoom(block); }))
        return false;
    const BlockLight light = lightAt(centreOf({ hit.block.x + hit.normal.x, hit.block.y + hit.normal.y, hit.block.z + hit.normal.z }));
    if (!applyEdit({ plan->blocks.data(), static_cast<std::size_t>(plan->count) }, light, false))
        return false;
    const Int3 first = plan->blocks[0].cell;
    if (blockDefinition(plan->blocks[0].id).shape == BlockShape::Chest)
        containers.placeChest(first);
    if (plan->blocks[0].id == Blocks::Sapling)
        containers.plant(first, dice.range(120.0f, 260.0f));
    ++statistics.blocksPlaced;
    useOneHeld();
    return true;
}

bool Session::leavesRoom(const PlacedBlock& block) const
{
    const BoxList boxes = shapeBoxes(block.id, BoxKind::Collision);
    return !player.intersects(block.cell, boxes) && (boxes.empty() || !creatures.occupies(block.cell));
}

void Session::mine(const Controls& controls, float seconds)
{
    if (!target || !(controls.primaryHeld || controls.primaryClicked)) {
        breaking = 0.0f;
        breakingCell.reset();
        return;
    }
    const Int3 cell = target->block;
    const BlockId id = world.getBlock(cell.x, cell.y, cell.z);
    if (creative()) {
        if (!controls.primaryClicked && breakCooldown > 0.0f)
            return;
        avatar.swing();
        breakCooldown = controls.primaryClicked ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        if (cell.y > WorldMinY)
            breakBlock(cell);
        return;
    }
    if (!breakingCell || *breakingCell != cell) {
        breaking = 0.0f;
        chipClock = 0.0f;
        breakingCell = cell;
    }
    const float needed = secondsToBreak(
        id,
        { .held = heldId(), .underwater = player.eyesInWater(), .grounded = player.grounded() || player.climbing() || player.inWater() });
    if (needed < 0.0f || (needed == 0.0f && breakCooldown > 0.0f))
        return;
    chipClock -= seconds;
    if (chipClock <= 0.0f) {
        chipClock = kChipSeconds;
        avatar.swing();
        if (sound && needed > 0.0f)
            sound->chip(id, centreOf(cell));
    }
    breaking = needed <= 0.0f ? 1.0f : breaking + seconds / needed;
    if (breaking < 1.0f)
        return;
    breaking = 0.0f;
    breakingCell.reset();
    breakCooldown = 0.16f;
    breakBlock(cell);
}

void Session::breakBlock(Int3 cell)
{
    const BlockId id = world.getBlock(cell.x, cell.y, cell.z);
    const Int3 front{ cell.x + target->normal.x, cell.y + target->normal.y, cell.z + target->normal.z };
    const PlacedBlock emptied{ cell, Air };
    const float needed = secondsToBreak(id, { .held = heldId() });
    if (!applyEdit({ &emptied, 1 }, lightAt(centreOf(front)), true))
        return;
    if (creative())
        return;
    ++statistics.blocksMined;
    vitals.exert(0.02f);
    const ItemDefinition& tool = itemDefinition(heldId());
    if (needed > 0.0f && tool.tool != ToolKind::None && tool.tool != ToolKind::Bow &&
        inventory.wearHand(tool.tool == ToolKind::Sword ? 2 : 1) && sound)
        sound->beside(Engine::Audio::Cue::ToolBreak, 0.8f);
    if (id == Blocks::RipeWheat)
        feat(Feat::Harvested);
}

void Session::collectChanges(std::span<const BlockChange> changes, ItemId tool)
{
    for (const BlockChange& change : changes) {
        if (change.after != Air && !isWater(change.after))
            continue;
        const glm::dvec3 middle = centreOf(change.cell) - glm::dvec3(0.0, 0.15, 0.0);
        const BlockDefinition& block = blockDefinition(change.before);
        if (block.shape == BlockShape::Chest && !containers.hasChest(change.cell) && !creative())
            chestAt(change.cell);
        drops.scatter(containers.empty(change.cell), middle);
        if (creative() || secondHalf(block))
            continue;
        const Loot loot = lootOf(change.before, tool, dice.next());
        drops.scatter(loot.items, middle);
        drops.spill(loot.experience, middle);
    }
}

bool Session::applyEdit(std::span<const PlacedBlock> blocks, BlockLight light, bool collectLoot)
{
    EditHistory::Changes changes;
    if (!world.setBlocks(blocks, ChunkManager::LightUpdate::Now, &changes))
        return false;
    showChanges(changes, light);
    if (collectLoot)
        collectChanges(changes, heldId());
    if (creative())
        history.record(std::move(changes));
    return true;
}

void Session::showChanges(std::span<const BlockChange> changes, BlockLight light)
{
    for (const BlockChange& change : changes)
        if (change.after == Air)
            debris.burst(change.cell, change.before, shapeBoxes(change.before, BoxKind::Visual), light);
    if (sound)
        sound->blocksChanged(changes);
}

void Session::stepThroughHistory(const Controls& controls)
{
    const EditHistory::CellCheck mayPlace = [this](const PlacedBlock& block) { return leavesRoom(block); };
    if (controls.undo)
        showChanges(history.undo(world, mayPlace), avatarLight);
    else if (controls.redo)
        showChanges(history.redo(world, mayPlace), avatarLight);
}

void Session::pickBlock(const RayHit& hit)
{
    const BlockId id = itemOf(world.getBlock(hit.block.x, hit.block.y, hit.block.z));
    if (std::find(kCreativeBlocks.begin(), kCreativeBlocks.end(), id) == kCreativeBlocks.end())
        return;
    const auto found = std::find_if(inventory.slots.begin(), inventory.slots.end(),
                                    [id](const ItemStack& stack) { return stack.id == id && !stack.empty(); });
    const auto slot = static_cast<std::size_t>(found - inventory.slots.begin());
    if (slot < kHotbarSize)
        inventory.selected = slot;
    else if (slot < kPackSize)
        std::swap(inventory.hand(), *found);
    else if (creative())
        inventory.hand() = { id, 1, 0 };
}

float Session::usingShare() const noexcept
{
    if (usingSeconds < 0.0f)
        return 0.0f;
    return std::clamp(usingSeconds / (usingItem == Items::RecallCrystal ? kRecallSeconds : kEatSeconds), 0.0f, 1.0f);
}

void Session::useHeld(const Controls& controls, float seconds)
{
    const ItemId held = heldId();
    const ItemDefinition& item = itemDefinition(held);
    if (item.tool == ToolKind::Bow) {
        const bool armed = creative() || inventory.count([](ItemId id) { return id == Items::Arrow; }) > 0;
        if (controls.secondaryHeld && armed && attackCooldown <= 0.0f)
            drawing = std::min(1.3f, drawing + seconds / kDrawSeconds);
        else if (drawing > 0.0f)
            shootBow();
        return;
    }
    drawing = 0.0f;
    if (usingSeconds >= 0.0f) {
        if (!controls.secondaryHeld || held != usingItem) {
            usingSeconds = -1.0f;
            return;
        }
        const float before = usingSeconds;
        usingSeconds += seconds;
        const bool recalls = held == Items::RecallCrystal;
        if (!recalls && sound && std::floor(before / 0.24f) != std::floor(usingSeconds / 0.24f))
            sound->beside(Engine::Audio::Cue::Bite, 0.6f);
        if (usingSeconds >= (recalls ? kRecallSeconds : kEatSeconds))
            finishUsing();
        return;
    }
    if (!controls.secondaryClicked && !(controls.secondaryHeld && item.hunger > 0))
        return;
    if (item.hunger > 0 && !creative() && vitals.canEat(item)) {
        usingSeconds = 0.0f;
        usingItem = held;
    } else if (held == Items::RecallCrystal) {
        usingSeconds = 0.0f;
        usingItem = held;
        if (sound)
            sound->beside(Engine::Audio::Cue::Warp, 0.8f);
    } else if (held == Items::WardenHeart && controls.secondaryClicked) {
        vitals.state.bonusHealth += 4;
        vitals.heal(vitals.maxHealth());
        useOneHeld();
        notice("The heart beats with yours", "Two extra hearts, for good.", Items::WardenHeart, true);
    } else if (item.armor != ArmorSlot::None && controls.secondaryClicked) {
        std::swap(inventory.hand(), inventory.armor[static_cast<std::size_t>(item.armor)]);
    }
}

void Session::finishUsing()
{
    const ItemId held = usingItem;
    usingSeconds = -1.0f;
    if (held == Items::RecallCrystal) {
        useOneHeld();
        teleport(home ? *home + glm::dvec3(0.0, 0.6, 0.0) : spawnPoint());
        feat(Feat::Recalled);
        return;
    }
    const ItemDefinition& food = itemDefinition(held);
    vitals.eat(food);
    if (held == Items::GoldenApple)
        vitals.heal(8.0f);
    if (held == Items::RottenFlesh && dice.chance(0.5f)) {
        vitals.exert(12.0f);
        chat.say("That did not taste right.", Tone::Quiet);
    }
    const bool warm = held == Items::CookedBeef || held == Items::CookedPork || held == Items::CookedMutton ||
                      held == Items::CookedChicken || held == Items::CookedVenison;
    feat(Feat::Ate, warm ? 1 : 0);
    useOneHeld();
}

void Session::shootBow()
{
    const float pull = std::min(drawing, 1.0f);
    drawing = 0.0f;
    if (pull < 0.15f)
        return;
    if (!creative() && !inventory.take([](ItemId id) { return id == Items::Arrow; }, 1))
        return;
    attackCooldown = 0.25f;
    const Pose& pose = player.pose();
    const glm::dvec3 way(pose.forward());
    const glm::dvec3 from = pose.position + way * 0.5 - glm::dvec3(0.0, 0.08, 0.0);
    const float power = 0.25f + 0.75f * pull * pull;
    creatures.shoot({ .position = from,
                      .previous = from,
                      .velocity = way * (kArrowSpeed * static_cast<double>(power)),
                      .damage = 2.0f + 7.0f * power,
                      .fromPlayer = true });
    if (sound)
        sound->beside(Engine::Audio::Cue::BowShot, 0.8f, 0.85f + 0.25f * pull);
    if (!creative() && inventory.wearHand() && sound)
        sound->beside(Engine::Audio::Cue::ToolBreak, 0.8f);
}
}

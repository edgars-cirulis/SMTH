#include "Session.hpp"

#include "engine/voxel/BlockShapes.hpp"
#include "mobs/Body.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
namespace Blocks = Engine::Voxel::Blocks;
using Engine::Audio::Cue;
using Engine::Voxel::BlockId;

constexpr float kTickSeconds = Player::kTickSeconds;
constexpr float kRepeatDelaySeconds = 0.30f;
constexpr double kArrowSpeed = 34.0;
constexpr double kBoltSpeed = 26.0;
constexpr double kThreatRange = 11.0;
constexpr float kParryDaze = 1.6f;
constexpr double kAimHelp = 0.90;

glm::dvec3 flat(const glm::dvec3& way)
{
    const glm::dvec3 level(way.x, 0.0, way.z);
    const double length = glm::length(level);
    return length > 1.0e-6 ? level / length : glm::dvec3(0.0);
}

std::string points(float amount)
{
    return std::to_string(std::max(1, static_cast<int>(std::lround(5.0f * amount))));
}
}

void Session::swingAs(SwingStyle style, float seconds)
{
    swingStyle = heldId() == kNoItem && style == SwingStyle::Chop ? SwingStyle::Punch : style;
    avatar.swing(seconds);
}

void Session::popup(const glm::dvec3& place, std::string text, Popup::Kind kind)
{
    if (popups.size() >= 24)
        popups.erase(popups.begin());
    popups.push_back({ place, std::move(text), kind, 0.0f, dice.range(-1.0f, 1.0f) });
}

void Session::showDamage(const glm::dvec3& place, float damage, bool strong)
{
    popup(place, points(damage), strong ? Popup::Kind::Strong : Popup::Kind::Damage);
    hitMark = 1.0f;
    hitStrong = strong;
}

void Session::watch(const Mob& mob)
{
    foe = mob.id;
    foeSeconds = 5.0f;
}

void Session::tickFeel(float seconds)
{
    const auto follow = [seconds](float& value, float wanted, float speed) {
        value += (wanted - value) * (1.0f - std::exp(-speed * seconds));
    };
    follow(guardAmount, fighter.guarding() ? 1.0f : 0.0f, 20.0f);
    follow(sprintAmount, player.sprinting() && player.grounded() && !player.inWater() ? 1.0f : 0.0f, 9.0f);
    landingDip = std::max(0.0f, landingDip - 3.6f * seconds);
    handLag = glm::clamp(handLag, glm::vec2(-1.0f), glm::vec2(1.0f)) * std::exp(-11.0f * seconds);
    hitMark = std::max(0.0f, hitMark - 5.0f * seconds);
    foeSeconds = std::max(0.0f, foeSeconds - seconds);
    for (Popup& shown : popups)
        shown.age += seconds;
    std::erase_if(popups, [](const Popup& shown) { return shown.age > 1.1f; });
    for (Practice& entry : practice)
        entry.age += seconds;
    if (banner && (banner->age += seconds) > 5.5f)
        banner.reset();
    if (weather.strikeCount() != strikesSeen) {
        strikesSeen = weather.strikeCount();
        shake = std::max(shake, 0.55f * weather.state().flash);
    }
}

void Session::act(const Controls& controls, float seconds)
{
    fighter.tick(seconds, creative());
    breakCooldown -= seconds;
    placeCooldown -= seconds;
    target.reset();
    aimedMob = 0;
    if (loading || dead() || sleeping > 0.0f) {
        breaking = 0.0f;
        breakingCell.reset();
        usingSeconds = -1.0f;
        drawing = 0.0f;
        fighter.guard(false);
        fighter.cancel();
        return;
    }
    if (creative())
        stepThroughHistory(controls);
    if (controls.dodge)
        dodge(controls.move);

    const Pose& pose = player.pose();
    target = findTarget(pose);
    const double wall = target ? glm::distance(pose.position, glm::dvec3(target->point[0], target->point[1], target->point[2])) : reach();
    Mob* mob = creatures.aimedAt(pose.position, pose.forward(), std::min(wall, creative() ? reach() : 4.0));
    aimedMob = mob ? mob->id : 0;
    if (mob)
        watch(*mob);

    if (controls.middleClicked && target)
        pickBlock(*target);
    fight(controls, seconds, wall);

    if (!controls.secondaryHeld)
        rightBusy = false;
    if (controls.secondaryClicked && usingSeconds < 0.0f) {
        const bool served =
            (mob && useMob(*mob)) || (target && !player.sneaking() && useBlock(*target)) || (target && useItemOnBlock(*target));
        if (served) {
            swingAs(SwingStyle::Place);
            placeCooldown = kRepeatDelaySeconds;
            rightBusy = true;
            return;
        }
    }
    if (target && isBlockItem(heldId()) && (controls.secondaryClicked || (controls.secondaryHeld && placeCooldown <= 0.0f)) &&
        placeBlock(*target, controls.secondaryClicked)) {
        swingAs(SwingStyle::Place);
        target = findTarget(pose);
    }
    useHeld(controls, seconds);

    const ItemDefinition& item = itemDefinition(heldId());
    const bool handsBusy = isBlockItem(heldId()) || item.hunger > 0 || item.tool == ToolKind::Bow || item.tool == ToolKind::Staff ||
                           item.armor != ArmorSlot::None || heldId() == Items::RecallCrystal || heldId() == Items::WardenHeart;
    const bool able = !handsBusy && (shielded() || isBlade(item.tool) || item.tool == ToolKind::Axe || threatened);
    fighter.guard(able && controls.secondaryHeld && !rightBusy && usingSeconds < 0.0f && !fighter.untouchable());
}

void Session::fight(const Controls& controls, float seconds, double wall)
{
    const ToolKind weapon = itemDefinition(heldId()).tool;
    if (weapon == ToolKind::Staff) {
        breaking = 0.0f;
        breakingCell.reset();
        if (controls.primaryClicked)
            castBolt();
        return;
    }
    const Pose& pose = player.pose();
    const auto foes = [&] {
        std::vector<Mob*> seen = creatures.facing(pose.position, pose.forward(), std::min(wall + 0.4, 3.4), kAimHelp);
        return !seen.empty() && traitsOf(seen.front()->kind).hostile;
    };
    const bool open = aimedMob != 0 || (threatened && foes()) || (isBlade(weapon) && (!target || threatened));
    if (controls.primaryClicked) {
        striking = open || !target;
        if (striking)
            if (const std::optional<Blow> blow = fighter.strike(weapon, skills, creative()))
                deliver(*blow, wall);
    }
    if (!controls.primaryHeld) {
        if (striking)
            if (const std::optional<Blow> blow = fighter.release(weapon, skills, creative()))
                deliver(*blow, wall);
        striking = false;
    }
    if (striking) {
        breaking = 0.0f;
        breakingCell.reset();
        if (strikes(weapon) && (open || fighter.chargeShare() > 0.0f))
            fighter.charge(seconds);
        return;
    }
    mine(controls, seconds);
}

void Session::deliver(const Blow& blow, double wall)
{
    swingAs(blow.style, blow.seconds);
    if (sound)
        sound->beside(Cue::Swish, blow.heavy ? 0.9f : 0.55f, blow.heavy ? 0.72f : 0.95f + 0.08f * static_cast<float>(blow.step));
    if (blow.heavy)
        player.push(glm::dvec3(player.pose().forward()) * glm::dvec3(3.0, 0.0, 3.0));
    const Pose& pose = player.pose();
    const double range = std::max(blow.reach, creative() ? reach() : 0.0);
    std::vector<Mob*> victims;
    if (Mob* aimed = creatures.aimedAt(pose.position, pose.forward(), std::min(wall, range)))
        victims.push_back(aimed);
    if (blow.sweeping || victims.empty()) {
        const std::vector<Mob*> nearby = creatures.facing(pose.position, pose.forward(), range, blow.sweeping ? 0.35 : kAimHelp);
        world.read([&](Engine::Voxel::BlockView& blocks) {
            for (Mob* mob : nearby) {
                const glm::dvec3 middle = mob->body.position + glm::dvec3(0.0, 0.6 * mob->body.height, 0.0);
                const bool wanted = blow.sweeping || victims.empty();
                if (wanted && !mob->tame && std::find(victims.begin(), victims.end(), mob) == victims.end() &&
                    seesThrough(pose.position, middle, blocks))
                    victims.push_back(mob);
            }
        });
    }
    if (victims.empty())
        return;
    const float riposte = fighter.spendRiposte();
    for (Mob* mob : victims)
        wound(*mob, blow, riposte);
    const ItemDefinition& tool = itemDefinition(heldId());
    if (creative())
        return;
    vitals.exert(blow.heavy ? 0.3f : 0.1f);
    if (strikes(tool.tool) && inventory.wearHand(isBlade(tool.tool) ? 1 : 2) && sound)
        sound->beside(Cue::ToolBreak, 0.8f);
}

void Session::wound(Mob& mob, const Blow& blow, float riposte)
{
    const ItemDefinition& tool = itemDefinition(heldId());
    const glm::dvec3 way = flat(glm::dvec3(player.pose().forward()));
    const glm::dvec3 facing(std::cos(mob.heading), 0.0, std::sin(mob.heading));
    const bool falling = player.verticalSpeed() < -0.5f && !player.grounded() && !player.inWater() && !player.climbing();
    const bool behind = tool.tool == ToolKind::Dagger && glm::dot(way, facing) > 0.45;
    float damage = (strikes(tool.tool) ? damageOf(inventory.hand()) : 1.0f) * blow.power * skills.meleeDamage() * riposte;
    damage *= (falling ? 1.3f : 1.0f) * (behind ? 1.9f : 1.0f) * (mob.exposed > 0.0f ? 1.35f : 1.0f);
    if (tool.tool == ToolKind::Axe && skills.has(Boon::Cleaver))
        damage *= 1.3f;
    if (skills.has(Boon::Executioner) && mob.health < mob.fullHealth() / 3.0f)
        damage *= 1.35f;
    if (creative())
        damage = std::max(damage, 8.0f);
    const bool strong = falling || behind || blow.heavy || riposte > 1.0f || mob.exposed > 0.0f;
    const double push = blow.push * (player.sprinting() ? 1.5 : 1.0);
    if (!creatures.hit(mob, damage, way * push + glm::dvec3(0.0, blow.heavy ? 5.2 : 3.8, 0.0), true, blow.stagger))
        return;
    watch(mob);
    const glm::dvec3 middle = mob.body.position + glm::dvec3(0.0, 0.65 * mob.body.height, 0.0);
    showDamage(mob.body.position + glm::dvec3(0.0, mob.body.height, 0.0), damage, strong);
    if (sound)
        sound->cue(Cue::Punch, middle, strong ? 1.0f : 0.7f, strong ? 0.85f : 1.0f);
    if (strong)
        shake = std::max(shake, 0.28f);
    if (strong || !mob.alive()) {
        const bool bony = mob.kind == MobKind::Skeleton || mob.kind == MobKind::Warden;
        debris.burst(
            { static_cast<int>(std::floor(middle.x)), static_cast<int>(std::floor(middle.y)), static_cast<int>(std::floor(middle.z)) },
            bony ? BlockId{ Blocks::Calcite } : BlockId{ Blocks::RedSand },
            [] {
                Engine::Voxel::BoxList chip;
                chip.add(5, 5, 5, 11, 11, 11);
                return chip;
            }(),
            lightAt(middle));
    }
    if (traitsOf(mob.kind).hostile || mob.angry)
        practise(Skill::Blades, 0.45f * std::min(damage, 12.0f));
    for (const Mob& other : creatures.all())
        if (other.tame && other.id != mob.id && !mob.tame)
            if (Mob* friendly = creatures.find(other.id))
                friendly->prey = mob.id;
}

void Session::dodge(const MoveInput& move)
{
    if (player.flying() || player.inWater() || player.climbing() || !fighter.dodge(skills, creative()))
        return;
    const float yaw = player.pose().yaw;
    const double ahead = (move.forward ? 1.0 : 0.0) - (move.back ? 1.0 : 0.0);
    const double aside = (move.right ? 1.0 : 0.0) - (move.left ? 1.0 : 0.0);
    const glm::dvec3 forward(std::cos(yaw), 0.0, std::sin(yaw));
    const glm::dvec3 right(-forward.z, 0.0, forward.x);
    glm::dvec3 way = forward * ahead + right * aside;
    way = glm::length(way) > 0.1 ? glm::normalize(way) : -forward;
    player.push(way * (player.grounded() ? 11.5 : 6.0) + glm::dvec3(0.0, player.grounded() ? 3.4 : 0.0, 0.0));
    landingDip = std::max(landingDip, 0.35f);
    if (sound)
        sound->beside(Cue::Swish, 0.5f, 0.62f);
}

void Session::guardAgainst(const CreatureEvents::Strike& strike)
{
    if (creative() || dead())
        return;
    const glm::dvec3 way(player.pose().forward());
    const glm::dvec3 incoming = flat(-strike.push);
    const Outcome outcome = fighter.defend(strike.damage, glm::dot(flat(way), incoming) > 0.15, shielded(), skills, false);
    const glm::dvec3 place = player.pose().position + way * 1.2 + glm::dvec3(0.0, -0.1, 0.0);
    switch (outcome.kind) {
        case Defence::Dodged:
            popup(place, "Dodged", Popup::Kind::Guard);
            practise(Skill::Guard, 3.0f);
            return;
        case Defence::Parried:
            creatures.daze(strike.attacker, kParryDaze);
            popup(place, "Parried", Popup::Kind::Guard);
            shake = std::max(shake, 0.35f);
            hitMark = 1.0f;
            hitStrong = true;
            practise(Skill::Guard, 6.0f + strike.damage);
            feat(Feat::Parried);
            if (sound)
                sound->beside(Cue::Parry, 0.9f, dice.range(0.95f, 1.05f));
            return;
        case Defence::Blocked:
        case Defence::Broken: {
            const bool broken = outcome.kind == Defence::Broken;
            popup(place, broken ? "Guard broken" : "Blocked", broken ? Popup::Kind::Harm : Popup::Kind::Guard);
            practise(Skill::Guard, 0.8f * strike.damage);
            player.push(0.35 * strike.push);
            if (sound)
                sound->beside(Cue::Clang, 0.8f, dice.range(0.9f, 1.1f));
            const bool snapped = shielded() ? wearItem(inventory.offhand, 1 + static_cast<int>(strike.damage / 3.0f))
                                            : (strikes(itemDefinition(heldId()).tool) && inventory.wearHand());
            if (snapped && sound)
                sound->beside(Cue::ToolBreak, 0.8f);
            hurtPlayer(outcome.damage, strike.harm);
            return;
        }
        case Defence::None:
            hurtPlayer(outcome.damage, strike.harm, strike.push);
            return;
    }
}

void Session::castBolt()
{
    if (!fighter.cast(13.0f, 0.42f, creative()))
        return;
    swingAs(SwingStyle::Stab, 0.36f);
    const Pose& pose = player.pose();
    const glm::dvec3 way(pose.forward());
    const glm::dvec3 from = pose.position + way * 0.6 + glm::dvec3(pose.right()) * 0.16 - glm::dvec3(0.0, 0.12, 0.0);
    creatures.shoot({ .position = from,
                      .previous = from,
                      .velocity = way * kBoltSpeed,
                      .damage = damageOf(inventory.hand()) * skills.arrowDamage(),
                      .fromPlayer = true,
                      .bolt = true });
    if (sound)
        sound->beside(Cue::Bolt, 0.8f, dice.range(0.92f, 1.08f));
    if (!creative() && inventory.wearHand() && sound)
        sound->beside(Cue::ToolBreak, 0.8f);
}

void Session::shootBow()
{
    const float pull = std::min(drawing, 1.0f);
    drawing = 0.0f;
    if (pull < 0.15f)
        return;
    if (!creative() && !inventory.take([](ItemId id) { return id == Items::Arrow; }, 1))
        return;
    fighter.rest(0.25f);
    const Pose& pose = player.pose();
    const glm::dvec3 way(pose.forward());
    const glm::dvec3 from = pose.position + way * 0.5 - glm::dvec3(0.0, 0.08, 0.0);
    const float power = 0.25f + 0.75f * pull * pull;
    const bool full = pull >= 1.0f;
    const float damage =
        (2.0f + 7.0f * power) * damageOf(inventory.hand()) * skills.arrowDamage() * (full && skills.has(Boon::HeavyDraw) ? 1.3f : 1.0f);
    const int count = full && skills.has(Boon::TwinShot) ? 2 : 1;
    for (int i = 0; i < count; ++i) {
        const glm::dvec3 aim = way + glm::dvec3(pose.right()) * (0.035 * i) + glm::dvec3(pose.up()) * (0.012 * i);
        creatures.shoot({ .position = from,
                          .previous = from,
                          .velocity = glm::normalize(aim) * (kArrowSpeed * static_cast<double>(power)),
                          .damage = damage,
                          .fromPlayer = true,
                          .spare = i > 0 });
    }
    if (sound)
        sound->beside(Cue::BowShot, 0.8f, 0.85f + 0.25f * pull);
    if (!creative() && inventory.wearHand() && sound)
        sound->beside(Cue::ToolBreak, 0.8f);
}

void Session::tickCreatures()
{
    CreatureEvents events = creatures.tick(kTickSeconds, world, quarry(), habitat());
    threatened = std::any_of(creatures.all().begin(), creatures.all().end(), [this](const Mob& mob) {
        return mob.alive() && !mob.tame && (traitsOf(mob.kind).hostile || mob.angry) && mob.alert > 0.3f &&
               glm::distance(mob.body.position, player.feetPosition()) < kThreatRange;
    });
    for (const CreatureEvents::Strike& strike : events.strikes) {
        guardAgainst(strike);
        if (strike.attacker != 0)
            for (const Mob& mob : creatures.all())
                if (mob.tame)
                    if (Mob* friendly = creatures.find(mob.id))
                        friendly->prey = strike.attacker;
    }
    for (const CreatureEvents::Wound& hit : events.wounds) {
        showDamage(hit.position, hit.damage, hit.precise);
        practise(Skill::Archery, 0.5f * std::min(hit.damage, 14.0f));
        if (const Mob* mob = creatures.find(hit.mob))
            watch(*mob);
        if (!hit.spare && !creative() && itemDefinition(heldId()).tool == ToolKind::Bow && skills.has(Boon::Fletcher) && dice.chance(0.5f))
            give({ Items::Arrow, 1, 0 });
    }
    for (CreatureEvents::Fallen& fallen : events.fallen) {
        const glm::dvec3 middle = fallen.position + glm::dvec3(0.0, 0.5, 0.0);
        drops.scatter(fallen.loot, middle);
        drops.spill(fallen.experience, middle);
        if (fallen.byPlayer) {
            if (traitsOf(fallen.kind).hostile) {
                ++statistics.monstersSlain;
                if (skills.has(Boon::SecondWind))
                    fighter.refresh(35.0f);
            }
            feat(Feat::Slew, static_cast<int>(fallen.kind));
            if (fallen.champion) {
                feat(Feat::Champion);
                chronicle.record(day, "Brought down a champion");
            }
        }
        if (fallen.kind == MobKind::Warden) {
            wardenDefeated = true;
            chat.say("The Crypt Warden has fallen. The crypt grows quiet.", Tone::Good);
            announce("The Crypt Warden has fallen", "The door it guarded stands open", 0x46d2f2);
            chronicle.record(day, "Ended the oath of the Crypt Warden");
        }
    }
    if (events.births > 0) {
        drops.spill(3, player.feetPosition() + glm::dvec3(0.0, 0.5, 0.0));
        feat(Feat::Bred);
        practise(Skill::Farming, 10.0f);
    }
    if (events.arrowsPicked > 0 && !creative()) {
        give({ Items::Arrow, static_cast<std::uint8_t>(events.arrowsPicked), 0 });
        if (sound)
            sound->beside(Cue::Pickup, 0.5f);
    }
    if (!sound)
        return;
    for (const CreatureEvents::Call& call : events.calls)
        sound->voice(static_cast<Engine::Audio::Speaker>(call.kind), static_cast<Engine::Audio::Mood>(call.voice), call.position,
                     call.voice == Voice::Idle ? 0.55f : 0.85f, call.child ? 1.45f : 1.0f);
    for (const CreatureEvents::Bang& bang : events.bangs) {
        switch (bang.noise) {
            case CreatureEvents::Noise::Bow:
                sound->cue(Cue::BowShot, bang.position, 0.8f);
                break;
            case CreatureEvents::Noise::ArrowLands:
                sound->cue(Cue::ArrowHit, bang.position, 0.7f);
                break;
            case CreatureEvents::Noise::Slam:
                sound->cue(Cue::Slam, bang.position, 1.0f);
                if (glm::distance(bang.position, player.feetPosition()) < 12.0)
                    shake = std::max(shake, 0.7f);
                break;
            case CreatureEvents::Noise::Birth:
                sound->cue(Cue::Pickup, bang.position, 0.7f, 0.7f);
                break;
        }
    }
}
}

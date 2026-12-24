#include "Drops.hpp"

#include "game/world/Record.hpp"
#include "game/world/SavedGame.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace Game {
namespace {
constexpr float kLifetime = 480.0f;
constexpr float kSparkLifetime = 180.0f;
constexpr std::size_t kMostDrops = 256;
constexpr std::size_t kMostSparks = 160;
constexpr double kPullRange = 2.3;
constexpr double kSparkRange = 6.0;
constexpr double kGatherRange = 0.75;
constexpr double kShown = 48.0;
constexpr BodyRules kLoose{ .gravity = 20.0, .drag = 0.3, .groundDrag = 9.0, .buoyancy = 34.0, .stepUp = 0.0, .bounce = 0.25 };
}

void Drops::toss(const ItemStack& stack, const glm::dvec3& position, const glm::dvec3& velocity, float delay)
{
    if (stack.empty())
        return;
    if (drops.size() >= kMostDrops)
        drops.erase(drops.begin());
    Drop drop;
    drop.body.position = position;
    drop.body.velocity = velocity;
    drop.body.halfWidth = 0.13;
    drop.body.height = 0.26;
    drop.previous = position;
    drop.stack = stack;
    drop.delay = delay;
    drops.push_back(drop);
}

void Drops::scatter(const std::vector<ItemStack>& stacks, const glm::dvec3& position, float delay)
{
    for (const ItemStack& stack : stacks) {
        const float angle = dice.range(0.0f, 2.0f * std::numbers::pi_v<float>);
        const float speed = dice.range(0.6f, 1.9f);
        toss(stack, position, { std::cos(angle) * speed, dice.range(2.0f, 3.4f), std::sin(angle) * speed }, delay);
    }
}

void Drops::spill(int experience, const glm::dvec3& position)
{
    while (experience > 0 && sparks.size() < kMostSparks) {
        const int value = experience >= 24 ? 12 : (experience >= 8 ? 4 : 1);
        experience -= value;
        const float angle = dice.range(0.0f, 2.0f * std::numbers::pi_v<float>);
        sparks.push_back({ .position = position,
                           .previous = position,
                           .velocity = { std::cos(angle) * 1.6, dice.range(2.4f, 4.4f), std::sin(angle) * 1.6 },
                           .value = value });
    }
}

void Drops::merge()
{
    for (std::size_t i = 0; i < drops.size(); ++i)
        for (std::size_t j = i + 1; j < drops.size(); ++j)
            if (sameKind(drops[i].stack, drops[j].stack) && !drops[j].stack.empty() && !drops[i].stack.empty() &&
                glm::distance(drops[i].body.position, drops[j].body.position) < 0.8)
                mergeInto(drops[i].stack, drops[j].stack);
    std::erase_if(drops, [](const Drop& drop) { return drop.stack.empty(); });
}

Drops::Gathered Drops::tick(float seconds, const Engine::Voxel::ChunkManager& world, const glm::dvec3& collector, Inventory* pack)
{
    Gathered gathered;
    if (drops.empty() && sparks.empty())
        return gathered;
    world.read([&](Engine::Voxel::BlockView& blocks) {
        for (Drop& drop : drops) {
            drop.previous = drop.body.position;
            const glm::dvec3 way = collector - drop.body.position;
            const double distance = glm::length(way);
            if (distance > 96.0)
                continue;
            drop.age += seconds;
            drop.delay -= seconds;
            const bool wanted =
                pack && drop.delay <= 0.0f && distance < kPullRange && pack->hasRoomFor({ drop.stack.id, 1, drop.stack.wear });
            if (wanted)
                drop.body.velocity += way / std::max(distance, 0.2) * (34.0 * seconds);
            moveBody(drop.body, seconds, kLoose, blocks);
            if (drop.body.inLava)
                drop.stack = {};
            if (wanted && distance < kGatherRange) {
                const std::uint8_t added = pack->add(drop.stack);
                if (added > 0)
                    gathered.items.push_back({ drop.stack.id, added, drop.stack.wear });
                drop.stack.count = static_cast<std::uint8_t>(drop.stack.count - added);
            }
        }
        for (Spark& spark : sparks) {
            spark.previous = spark.position;
            spark.age += seconds;
            const glm::dvec3 way = collector - spark.position;
            const double distance = glm::length(way);
            spark.velocity.y -= 14.0 * seconds;
            if (pack && spark.age > 0.35f && distance < kSparkRange)
                spark.velocity += way / std::max(distance, 0.2) * ((60.0 - 6.0 * distance) * seconds);
            spark.velocity *= std::exp(-2.6 * seconds);
            const glm::dvec3 next = spark.position + spark.velocity * static_cast<double>(seconds);
            const Engine::Voxel::BlockId cell = blocks.get(static_cast<int>(std::floor(next.x)), static_cast<int>(std::floor(next.y - 0.1)),
                                                           static_cast<int>(std::floor(next.z)));
            if (Engine::Voxel::blockDefinition(cell).solid)
                spark.velocity.y = std::max(spark.velocity.y, 0.6);
            else
                spark.position = next;
            if (pack && spark.age > 0.35f && distance < kGatherRange) {
                gathered.experience += spark.value;
                spark.value = 0;
            }
        }
    });
    merge();
    std::erase_if(drops, [](const Drop& drop) { return drop.age > kLifetime || drop.body.position.y < -90.0; });
    std::erase_if(sparks, [](const Spark& spark) { return spark.value == 0 || spark.age > kSparkLifetime; });
    return gathered;
}

void Drops::append(std::vector<Engine::Render::AvatarInstance>& out,
                   const glm::dvec3& origin,
                   const glm::dvec3& eyes,
                   float blend,
                   const std::function<BlockLight(const glm::dvec3&)>& light) const
{
    for (const Drop& drop : drops) {
        const glm::dvec3 position = glm::mix(drop.previous, drop.body.position, static_cast<double>(blend));
        if (glm::distance(position, eyes) > kShown)
            continue;
        const ItemModel& model = itemModel(drop.stack.id);
        const float turn = drop.age * 1.7f;
        const float size = model.grip == Grip::Block ? 0.27f : 0.40f;
        const float lift = 0.5f * size + 0.05f + 0.045f * std::sin(drop.age * 2.6f);
        const BlockLight around = light(position + glm::dvec3(0.0, 0.3, 0.0));
        const int copies = drop.stack.count > 32 ? 3 : (drop.stack.count > 1 ? 2 : 1);
        for (int i = 0; i < copies; ++i) {
            const glm::vec3 aside = glm::vec3(0.075f, 0.055f, 0.06f) * static_cast<float>(i);
            const glm::quat spin = glm::angleAxis(turn, glm::vec3(0.0f, 1.0f, 0.0f));
            appendItem(out, model, { glm::vec3(position - origin) + glm::vec3(0.0f, lift, 0.0f) + spin * aside, spin, size }, around);
        }
    }
    for (const Spark& spark : sparks) {
        const glm::dvec3 position = glm::mix(spark.previous, spark.position, static_cast<double>(blend));
        if (glm::distance(position, eyes) > kShown)
            continue;
        const float size = 0.05f + 0.012f * static_cast<float>(spark.value) + 0.012f * std::sin(spark.age * 9.0f);
        const glm::quat turn = glm::angleAxis(spark.age * 3.0f, glm::normalize(glm::vec3(0.4f, 1.0f, 0.2f)));
        Engine::Render::AvatarInstance instance;
        instance.rotation = { turn.x, turn.y, turn.z, turn.w };
        instance.position = glm::vec3(position - origin) - turn * glm::vec3(0.5f * size) + glm::vec3(0.0f, 0.12f, 0.0f);
        instance.scale = size;
        instance.skyLight = 1.0f;
        instance.blockLight = 1.0f;
        std::array<Engine::Voxel::BlockTile, 6> tiles;
        tiles.fill(Engine::Voxel::BlockTile::EyeCold);
        instance.tilesLow = packTiles(tiles, 0);
        instance.tilesHigh = packTiles(tiles, 4);
        instance.tint = packTint(0x9dff5a, 0.55f);
        out.push_back(instance);
    }
}

void Drops::clear()
{
    drops.clear();
    sparks.clear();
}

std::string Drops::save() const
{
    std::string text;
    for (const Drop& drop : drops)
        text += std::to_string(drop.body.position.x) + " " + std::to_string(drop.body.position.y) + " " +
                std::to_string(drop.body.position.z) + " " + std::to_string(static_cast<int>(drop.age)) + " " + encodeStack(drop.stack) +
                "\n";
    return text;
}

void Drops::load(const std::string& text)
{
    for (const std::string_view row : splitText(text, '\n')) {
        const std::vector<std::string_view> parts = splitText(row, ' ');
        if (parts.size() != 5)
            continue;
        const glm::dvec3 position{ Record::number(parts[0], 0.0), Record::number(parts[1], -1000.0), Record::number(parts[2], 0.0) };
        const ItemStack stack = decodeStack(parts[4]);
        if (stack.empty() || !std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z) || position.y < -90.0)
            continue;
        toss(stack, position, {});
        drops.back().age = std::clamp(Record::number(parts[3], 0.0f), 0.0f, kLifetime);
    }
}
}

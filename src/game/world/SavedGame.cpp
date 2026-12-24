#include "SavedGame.hpp"

#include "Record.hpp"

#include <algorithm>
#include <cmath>
#include <random>
#include <system_error>

namespace Game {
namespace {
constexpr std::string_view kStackSeparator = "*";

template <std::size_t kCount>
std::uint8_t indexOf(const std::array<std::string_view, kCount>& names, std::string_view name, std::uint8_t missing)
{
    const auto found = std::find(names.begin(), names.end(), name);
    return found == names.end() ? missing : static_cast<std::uint8_t>(found - names.begin());
}

template <typename Name, std::size_t kCount>
std::string_view nameOf(const std::array<std::string_view, kCount>& names, Name value)
{
    return names[std::min(static_cast<std::size_t>(value), kCount - 1)];
}
}

std::string encodeStack(const ItemStack& stack)
{
    if (stack.empty())
        return {};
    std::string text(itemKey(stack.id));
    text += kStackSeparator;
    text += std::to_string(stack.count);
    if (stack.wear > 0 || stack.quality != Quality::Common) {
        text += kStackSeparator;
        text += std::to_string(stack.wear);
    }
    if (stack.quality != Quality::Common) {
        text += kStackSeparator;
        text += std::to_string(static_cast<int>(stack.quality));
    }
    return text;
}

ItemStack decodeStack(std::string_view text)
{
    const std::vector<std::string_view> parts = splitText(text, kStackSeparator[0]);
    const std::optional<ItemId> id = parts.front().empty() ? std::nullopt : findItem(parts.front());
    if (!id)
        return {};
    ItemStack stack{ *id, 1, 0 };
    if (parts.size() > 1)
        stack.count = static_cast<std::uint8_t>(std::clamp<int>(Record::number<int>(parts[1], 1), 0, maxStackOf(*id)));
    if (parts.size() > 2)
        stack.wear = Record::number<std::uint16_t>(parts[2], 0);
    if (parts.size() > 3 && hasQuality(*id))
        stack.quality = static_cast<Quality>(std::clamp<int>(Record::number<int>(parts[3], 0), 0, static_cast<int>(kQualities) - 1));
    return stack.count == 0 ? ItemStack{} : stack;
}

std::string encodeStacks(std::span<const ItemStack> stacks)
{
    std::string text;
    for (std::size_t i = 0; i < stacks.size(); ++i) {
        if (i > 0)
            text += ',';
        text += encodeStack(stacks[i]);
    }
    return text;
}

void decodeStacks(std::string_view text, std::span<ItemStack> stacks)
{
    std::size_t index = 0;
    for (const std::string_view part : splitText(text, ',')) {
        if (index == stacks.size())
            break;
        stacks[index++] = decodeStack(part);
    }
}

std::string encodeGame(const SavedGame& game)
{
    const WorldRules& rules = game.rules;
    Record record;
    record.set("name", rules.name);
    record.set("seed_text", rules.seedText);
    record.set("mode", nameOf(kModeNames, rules.mode));
    record.set("difficulty", nameOf(kDifficultyNames, rules.difficulty));
    record.set("kind", nameOf(kWorldKindNames, rules.kind));
    record.set("hardcore", rules.hardcore);
    record.set("villages", rules.villages);
    record.set("caves", rules.caves);
    record.set("commands", rules.commands);
    record.set("keep_inventory", rules.keepInventory);
    record.set("monsters", rules.monsters);
    record.set("animals", rules.animals);
    record.set("weather", rules.weather);
    record.set("daylight_cycle", rules.daylightCycle);
    record.set("starter_kit", rules.starterKit);
    record.set("waystones", rules.waystones);
    record.set("day_minutes", rules.dayMinutes);

    record.set("health", game.vitals.health);
    record.set("hunger", game.vitals.hunger);
    record.set("saturation", game.vitals.saturation);
    record.set("exhaustion", game.vitals.exhaustion);
    record.set("air", game.vitals.air);
    record.set("experience", game.vitals.experience);
    record.set("bonus_health", game.vitals.bonusHealth);
    record.set("pack", encodeStacks(game.inventory.slots));
    record.set("armor", encodeStacks(game.inventory.armor));
    record.set("offhand", encodeStack(game.inventory.offhand));
    record.set("selected", game.inventory.selected);
    if (game.home) {
        record.set("home_x", game.home->x);
        record.set("home_y", game.home->y);
        record.set("home_z", game.home->z);
    }
    record.set("warden_defeated", game.wardenDefeated);
    record.set("day", game.day);
    std::string goals;
    for (const std::string& goal : game.goals)
        goals += (goals.empty() ? "" : ",") + goal;
    record.set("goals", goals);
    record.set("play_seconds", game.statistics.playSeconds);
    record.set("blocks_mined", game.statistics.blocksMined);
    record.set("blocks_placed", game.statistics.blocksPlaced);
    record.set("monsters_slain", game.statistics.monstersSlain);
    record.set("items_crafted", game.statistics.itemsCrafted);
    record.set("deaths", game.statistics.deaths);
    record.set("distance", game.statistics.distance);
    return record.text();
}

SavedGame decodeGame(const std::string& text)
{
    const Record record = Record::parse(text);
    SavedGame game;
    WorldRules& rules = game.rules;
    rules.name = record.get("name", rules.name);
    rules.seedText = record.get("seed_text", "");
    rules.mode = static_cast<GameMode>(indexOf(kModeNames, record.get("mode", "creative"), 1));
    rules.difficulty = static_cast<Difficulty>(indexOf(kDifficultyNames, record.get("difficulty", "normal"), 2));
    rules.kind = static_cast<WorldKind>(indexOf(kWorldKindNames, record.get("kind", "normal"), 0));
    rules.hardcore = record.get("hardcore", false);
    rules.villages = record.get("villages", true);
    rules.caves = record.get("caves", true);
    rules.commands = record.get("commands", true);
    rules.keepInventory = record.get("keep_inventory", false);
    rules.monsters = record.get("monsters", true);
    rules.animals = record.get("animals", true);
    rules.weather = record.get("weather", true);
    rules.daylightCycle = record.get("daylight_cycle", true);
    rules.starterKit = record.get("starter_kit", false);
    rules.waystones = record.get("waystones", false);
    rules.dayMinutes = std::clamp(record.get("day_minutes", 20), 5, 120);

    const auto bounded = [&](std::string_view key, float missing, float low, float high) {
        const float value = record.get(key, missing);
        return std::isfinite(value) ? std::clamp(value, low, high) : missing;
    };
    game.vitals.experience = std::max(0, record.get("experience", 0));
    game.vitals.bonusHealth = std::clamp(record.get("bonus_health", 0), 0, 40);
    game.vitals.health = bounded("health", Vitals::kBaseHealth, 0.0f, 100.0f);
    game.vitals.hunger = bounded("hunger", Vitals::kFullHunger, 0.0f, Vitals::kFullHunger);
    game.vitals.saturation = bounded("saturation", 5.0f, 0.0f, Vitals::kFullHunger);
    game.vitals.exhaustion = bounded("exhaustion", 0.0f, 0.0f, 100.0f);
    game.vitals.air = bounded("air", 1.0f, 0.0f, 1.0f);
    decodeStacks(record.get("pack", ""), game.inventory.slots);
    decodeStacks(record.get("armor", ""), game.inventory.armor);
    game.inventory.offhand = decodeStack(record.get("offhand", ""));
    game.inventory.selected = std::min<std::size_t>(record.get<std::size_t>("selected", 0), kHotbarSize - 1);
    if (record.find("home_x")) {
        const glm::dvec3 home{ record.get("home_x", 0.0), record.get("home_y", 0.0), record.get("home_z", 0.0) };
        if (std::isfinite(home.x) && std::isfinite(home.y) && std::isfinite(home.z))
            game.home = home;
    }
    game.wardenDefeated = record.get("warden_defeated", false);
    game.day = std::max(1, record.get("day", 1));
    const std::string goals = record.get("goals", "");
    for (const std::string_view goal : splitText(goals, ','))
        if (!goal.empty())
            game.goals.emplace_back(goal);
    game.statistics.playSeconds = record.get("play_seconds", 0.0);
    game.statistics.blocksMined = record.get<std::int64_t>("blocks_mined", 0);
    game.statistics.blocksPlaced = record.get<std::int64_t>("blocks_placed", 0);
    game.statistics.monstersSlain = record.get<std::int64_t>("monsters_slain", 0);
    game.statistics.itemsCrafted = record.get<std::int64_t>("items_crafted", 0);
    game.statistics.deaths = record.get<std::int64_t>("deaths", 0);
    game.statistics.distance = record.get("distance", 0.0);
    return game;
}

std::uint32_t seedFromText(std::string_view text)
{
    while (!text.empty() && text.front() == ' ')
        text.remove_prefix(1);
    while (!text.empty() && text.back() == ' ')
        text.remove_suffix(1);
    std::int64_t number = 0;
    const std::from_chars_result parsed = std::from_chars(text.data(), text.data() + text.size(), number);
    if (!text.empty() && parsed.ec == std::errc{} && parsed.ptr == text.data() + text.size()) {
        const auto bits = static_cast<std::uint64_t>(number);
        return static_cast<std::uint32_t>(bits ^ (bits >> 32 == 0 || number < 0 ? 0 : bits >> 32));
    }
    std::uint32_t hash = 2166136261u;
    for (const char c : text) {
        hash ^= static_cast<unsigned char>(c);
        hash *= 16777619u;
    }
    return hash;
}

std::string randomSeedText()
{
    std::random_device device;
    return std::to_string(static_cast<std::uint32_t>(device()));
}

int seaLevelOf(WorldKind kind) noexcept
{
    switch (kind) {
        case WorldKind::Islands:
            return 78;
        case WorldKind::Highlands:
            return 48;
        case WorldKind::Normal:
            break;
    }
    return 63;
}
}

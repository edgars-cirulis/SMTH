#include "Commands.hpp"

#include "game/Session.hpp"
#include "game/world/Record.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <cmath>
#include <functional>
#include <numbers>
#include <optional>

namespace Game {
namespace {
using Words = std::vector<std::string>;

struct Command {
    std::string_view name;
    std::string_view usage;
    std::string_view about;
    bool open = false;
    bool (*run)(Session&, const Words&) = nullptr;
    std::vector<std::string> (*suggest)(const Session&, std::size_t) = nullptr;
};

constexpr std::array<std::pair<std::string_view, float>, 6> kTimes{
    { { "sunrise", 6.0f }, { "day", 8.0f }, { "noon", 12.0f }, { "sunset", 18.6f }, { "night", 21.0f }, { "midnight", 0.0f } }
};
constexpr std::array<std::string_view, 4> kWeathers{ "auto", "clear", "rain", "thunder" };
constexpr std::array<std::string_view, 5> kPlaces{ "spawn", "home", "crypt", "village", "waystone" };
constexpr std::array<std::string_view, 6> kRules{ "keep_inventory", "monsters", "animals", "daylight_cycle", "weather", "commands" };

std::string lower(std::string_view text)
{
    std::string out(text);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

Words wordsOf(std::string_view line)
{
    Words words;
    for (const std::string_view part : splitText(line, ' '))
        if (!part.empty())
            words.push_back(lower(part));
    return words;
}

template <std::size_t kCount>
std::vector<std::string> listOf(const std::array<std::string_view, kCount>& names)
{
    return { names.begin(), names.end() };
}

template <std::size_t kCount>
std::optional<std::size_t> indexIn(const std::array<std::string_view, kCount>& names, std::string_view name)
{
    const auto found = std::find(names.begin(), names.end(), name);
    return found == names.end() ? std::nullopt : std::optional(static_cast<std::size_t>(found - names.begin()));
}

std::string joined(const std::vector<std::string>& names)
{
    std::string text;
    for (const std::string& name : names)
        text += (text.empty() ? "" : ", ") + name;
    return text;
}

int numberOr(const Words& words, std::size_t index, int missing)
{
    return words.size() > index ? Record::number(words[index], missing) : missing;
}

std::optional<double> coordinate(std::string_view word, double here)
{
    if (word.starts_with('~')) {
        if (word.size() == 1)
            return here;
        const double offset = Record::number(word.substr(1), std::nan(""));
        return std::isfinite(offset) ? std::optional(here + offset) : std::nullopt;
    }
    const double value = Record::number(word, std::nan(""));
    return std::isfinite(value) ? std::optional(value) : std::nullopt;
}

bool bad(Session& session, const std::string& text)
{
    session.chat.say(text, Tone::Bad);
    return true;
}

bool gamemode(Session& session, const Words& words)
{
    if (words.size() < 2)
        return false;
    const std::string& name = words[1];
    const std::optional<std::size_t> mode =
        name == "s" ? std::optional<std::size_t>(0) : (name == "c" ? std::optional<std::size_t>(1) : indexIn(kModeNames, name));
    if (!mode)
        return false;
    if (session.rules.hardcore && *mode == 1)
        return bad(session, "A hardcore world stays in survival.");
    session.setMode(static_cast<GameMode>(*mode));
    session.chat.say("Game mode: " + titleCase(kModeNames[*mode]));
    return true;
}

bool give(Session& session, const Words& words)
{
    if (words.size() < 2)
        return false;
    const std::optional<ItemId> item = findItem(words[1]);
    if (!item)
        return bad(session, "There is no item called " + words[1] + ".");
    int amount = std::clamp(numberOr(words, 2, 1), 1, 2304);
    session.chat.say("Received " + std::to_string(amount) + " x " + itemName(*item));
    while (amount > 0) {
        const int portion = std::min(amount, static_cast<int>(maxStackOf(*item)));
        session.give({ *item, static_cast<std::uint8_t>(portion), 0 });
        amount -= portion;
    }
    return true;
}

bool setTime(Session& session, const Words& words)
{
    if (words.size() < 2) {
        const int minutes = static_cast<int>(session.timeOfDayHours * 60.0f);
        const std::string rest = std::to_string(minutes % 60);
        session.chat.say("Day " + std::to_string(session.day) + ", " + std::to_string(minutes / 60) + ":" + (rest.size() < 2 ? "0" : "") +
                         rest);
        return true;
    }
    const std::string& name = words.size() > 2 && (words[1] == "set") ? words[2] : words[1];
    for (const auto& [key, hour] : kTimes) {
        if (key == name) {
            session.timeOfDayHours = hour;
            session.chat.say("Time set to " + name + ".");
            return true;
        }
    }
    const float hours = Record::number(name, std::nanf(""));
    if (!std::isfinite(hours) || hours < 0.0f || hours >= 24.0f)
        return false;
    session.timeOfDayHours = hours;
    session.chat.say("Time set to " + name + " o'clock.");
    return true;
}

bool setWeather(Session& session, const Words& words)
{
    const std::optional<std::size_t> kind = words.size() < 2 ? std::nullopt : indexIn(kWeathers, words[1]);
    if (!kind)
        return false;
    constexpr std::array<Engine::WeatherMode, 4> modes{ Engine::WeatherMode::Auto, Engine::WeatherMode::Clear, Engine::WeatherMode::Storm,
                                                        Engine::WeatherMode::Thunder };
    session.weather.setMode(modes[*kind]);
    session.chat.say("Weather: " + words[1] + ".");
    return true;
}

bool teleport(Session& session, const Words& words)
{
    const glm::dvec3 here = session.player.feetPosition();
    if (words.size() == 2 && words[1] == "home") {
        session.teleport(session.home.value_or(session.spawnPoint()) + glm::dvec3(0.0, 0.6, 0.0));
        return true;
    }
    if (words.size() == 2 && words[1] == "spawn") {
        session.teleport(session.spawnPoint());
        return true;
    }
    if (words.size() != 4 && words.size() != 3)
        return false;
    const std::optional<double> x = coordinate(words[1], here.x);
    const std::optional<double> z = coordinate(words.back(), here.z);
    if (!x || !z)
        return false;
    constexpr double kFarthest = Engine::Voxel::WorldBorderBlocks - 32;
    if (std::abs(*x) > kFarthest || std::abs(*z) > kFarthest)
        return bad(session, "That is beyond the edge of the world.");
    std::optional<double> y =
        words.size() == 4 ? coordinate(words[2], here.y)
                          : std::optional(session.surfaceAt(static_cast<int>(std::floor(*x)), static_cast<int>(std::floor(*z))) + 2.0);
    if (!y)
        return false;
    session.teleport({ *x, std::clamp(*y, double(Engine::Voxel::WorldMinY), double(Engine::Voxel::WorldMaxY)), *z });
    session.chat.say("Moved.");
    return true;
}

bool goSpawn(Session& session, const Words&)
{
    session.teleport(session.spawnPoint());
    return true;
}

bool setSpawn(Session& session, const Words&)
{
    session.home = session.player.feetPosition();
    session.chat.say("Home set here. A bed must stand here to return after death.");
    return true;
}

bool summon(Session& session, const Words& words)
{
    const std::optional<MobKind> kind = words.size() < 2 ? std::nullopt : findMob(words[1]);
    if (!kind)
        return false;
    const int amount = std::clamp(numberOr(words, 2, 1), 1, 20);
    const Pose& pose = session.player.pose();
    const glm::dvec3 ahead = session.player.feetPosition() + glm::dvec3(std::cos(pose.yaw), 0.15, std::sin(pose.yaw)) * 3.0;
    for (int i = 0; i < amount; ++i)
        session.creatures.spawn(*kind, ahead + glm::dvec3(0.02 * i, 0.0, 0.03 * i), pose.yaw + std::numbers::pi_v<float>);
    session.chat.say("Summoned " + std::string(traitsOf(*kind).name) + (amount > 1 ? " x" + std::to_string(amount) : "") + ".");
    return true;
}

bool kill(Session& session, const Words& words)
{
    if (words.size() < 2 || words[1] == "me") {
        if (session.creative())
            return bad(session, "You cannot be hurt in creative mode.");
        session.hurtPlayer(10000.0f, Harm::Command);
        return true;
    }
    const std::optional<MobKind> kind = findMob(words[1]);
    if (!kind && words[1] != "monsters" && words[1] != "animals" && words[1] != "all")
        return false;
    const int gone = session.creatures.remove([&](const Mob& mob) {
        if (kind)
            return mob.kind == *kind;
        return words[1] == "all" || traitsOf(mob.kind).hostile == (words[1] == "monsters");
    });
    session.chat.say("Removed " + std::to_string(gone) + " creatures.");
    return true;
}

bool heal(Session& session, const Words&)
{
    session.vitals.heal(session.vitals.maxHealth());
    session.chat.say("Health restored.");
    return true;
}

bool feed(Session& session, const Words&)
{
    session.vitals.state.hunger = Vitals::kFullHunger;
    session.vitals.state.saturation = 10.0f;
    session.chat.say("Hunger restored.");
    return true;
}

bool seed(Session& session, const Words&)
{
    session.chat.say("Seed: " + (session.rules.seedText.empty() ? std::to_string(session.worldSeed) : session.rules.seedText));
    return true;
}

bool difficulty(Session& session, const Words& words)
{
    const std::optional<std::size_t> level = words.size() < 2 ? std::nullopt : indexIn(kDifficultyNames, words[1]);
    if (!level)
        return false;
    if (session.rules.hardcore)
        return bad(session, "A hardcore world stays on hard.");
    session.rules.difficulty = static_cast<Difficulty>(*level);
    session.chat.say("Difficulty: " + titleCase(words[1]) + ".");
    return true;
}

bool experience(Session& session, const Words& words)
{
    if (words.size() < 2)
        return false;
    const int amount = std::clamp(numberOr(words, 1, 0), 0, 1000000);
    session.gainExperience(amount);
    session.chat.say("Gained " + std::to_string(amount) + " experience.");
    return true;
}

bool trainSkill(Session& session, const Words& words)
{
    if (words.size() < 3)
        return false;
    for (std::size_t i = 0; i < kSkills; ++i) {
        const auto skill = static_cast<Skill>(i);
        if (skillInfo(skill).key != words[1])
            continue;
        session.practise(skill, static_cast<float>(std::clamp(numberOr(words, 2, 0), 0, 100000)));
        session.chat.say(std::string(skillInfo(skill).name) + " is level " + std::to_string(session.skills.level(skill)) + ".");
        return true;
    }
    return bad(session, "There is no skill called " + words[1] + ".");
}

bool tearRift(Session& session, const Words&)
{
    return session.openRift(true) || bad(session, "There is no room for a rift here.");
}

bool clearPack(Session& session, const Words&)
{
    session.inventory.clear();
    session.chat.say("The pack is empty.");
    return true;
}

bool locate(Session& session, const Words& words)
{
    if (words.size() < 2 || !indexIn(kPlaces, words[1]))
        return false;
    const std::optional<std::string> place = session.locate(words[1]);
    session.chat.say(place ? titleCase(words[1]) + ": " + *place : "Nothing like that was found nearby.");
    return true;
}

bool rule(Session& session, const Words& words)
{
    const std::optional<std::size_t> which = words.size() < 2 ? std::nullopt : indexIn(kRules, words[1]);
    if (!which)
        return false;
    WorldRules& rules = session.rules;
    const std::array<bool*, kRules.size()> values{ &rules.keepInventory, &rules.monsters, &rules.animals,
                                                   &rules.daylightCycle, &rules.weather,  &rules.commands };
    if (words.size() > 2) {
        if (words[2] != "on" && words[2] != "off")
            return false;
        *values[*which] = words[2] == "on";
        if (values[*which] == &rules.weather)
            session.weather.setMode(rules.weather ? Engine::WeatherMode::Auto : Engine::WeatherMode::Clear);
    }
    session.chat.say(titleCase(words[1]) + ": " + (*values[*which] ? "on" : "off"));
    return true;
}

bool help(Session& session, const Words& words);

std::vector<std::string> suggestModes(const Session&, std::size_t index)
{
    return index == 1 ? listOf(kModeNames) : std::vector<std::string>{};
}
std::vector<std::string> suggestItems(const Session&, std::size_t index)
{
    std::vector<std::string> names;
    if (index != 1)
        return names;
    for (ItemId id = kFirstItem; id <= Items::LastItem; ++id)
        names.emplace_back(itemKey(id));
    for (const Engine::Voxel::BlockId id : Engine::Voxel::kCreativeBlocks)
        names.emplace_back(itemKey(id));
    return names;
}
std::vector<std::string> suggestTimes(const Session&, std::size_t index)
{
    std::vector<std::string> names;
    if (index == 1)
        for (const auto& [key, hour] : kTimes)
            names.emplace_back(key);
    return names;
}
std::vector<std::string> suggestWeather(const Session&, std::size_t index)
{
    return index == 1 ? listOf(kWeathers) : std::vector<std::string>{};
}
std::vector<std::string> suggestMobs(const Session&, std::size_t index)
{
    std::vector<std::string> names;
    if (index == 1)
        for (std::size_t kind = 0; kind < kMobKinds; ++kind)
            names.emplace_back(traitsOf(static_cast<MobKind>(kind)).key);
    return names;
}
std::vector<std::string> suggestKill(const Session& session, std::size_t index)
{
    std::vector<std::string> names = suggestMobs(session, index);
    if (index == 1)
        names.insert(names.begin(), { "me", "monsters", "animals", "all" });
    return names;
}
std::vector<std::string> suggestSkills(const Session&, std::size_t index)
{
    std::vector<std::string> names;
    if (index == 1)
        for (std::size_t i = 0; i < kSkills; ++i)
            names.emplace_back(skillInfo(static_cast<Skill>(i)).key);
    return names;
}
std::vector<std::string> suggestDifficulty(const Session&, std::size_t index)
{
    return index == 1 ? listOf(kDifficultyNames) : std::vector<std::string>{};
}
std::vector<std::string> suggestPlaces(const Session&, std::size_t index)
{
    return index == 1 ? listOf(kPlaces) : std::vector<std::string>{};
}
std::vector<std::string> suggestTeleport(const Session&, std::size_t index)
{
    return index == 1 ? std::vector<std::string>{ "home", "spawn", "~" } : std::vector<std::string>{ "~" };
}
std::vector<std::string> suggestRules(const Session&, std::size_t index)
{
    return index == 1 ? listOf(kRules) : (index == 2 ? std::vector<std::string>{ "on", "off" } : std::vector<std::string>{});
}

const std::array<Command, 21>& commands()
{
    static const std::array<Command, 21> table{ {
        { "help", "/help [command]", "Lists the commands", true, help },
        { "gamemode", "/gamemode survival|creative", "Changes how you play", false, gamemode, suggestModes },
        { "give", "/give item [amount]", "Puts items in your pack", false, give, suggestItems },
        { "time", "/time [day|night|noon|0-23.9]", "Shows or sets the time", false, setTime, suggestTimes },
        { "weather", "/weather auto|clear|rain|thunder", "Changes the weather", false, setWeather, suggestWeather },
        { "tp", "/tp x [y] z  or  /tp home|spawn", "Moves you; ~ means from here", false, teleport, suggestTeleport },
        { "spawn", "/spawn", "Returns you to the first place", false, goSpawn },
        { "sethome", "/sethome", "Sets your home here", false, setSpawn },
        { "summon", "/summon creature [amount]", "Calls creatures", false, summon, suggestMobs },
        { "kill", "/kill [me|monsters|animals|all|creature]", "Removes creatures or yourself", false, kill, suggestKill },
        { "heal", "/heal", "Restores health", false, heal },
        { "feed", "/feed", "Fills hunger", false, feed },
        { "seed", "/seed", "Shows the world seed", true, seed },
        { "difficulty", "/difficulty peaceful|easy|normal|hard", "Changes the difficulty", false, difficulty, suggestDifficulty },
        { "xp", "/xp amount", "Adds experience", false, experience },
        { "clear", "/clear", "Empties your pack", false, clearPack },
        { "skill", "/skill name amount", "Trains a skill", false, trainSkill, suggestSkills },
        { "rift", "/rift", "Tears the sky open near you", false, tearRift },
        { "locate", "/locate spawn|home|crypt|village|waystone", "Finds a place", false, locate, suggestPlaces },
        { "rule", "/rule name [on|off]", "Shows or changes a world rule", false, rule, suggestRules },
        { "goals", "/goals", "Shows how many goals you reached", true,
          [](Session& session, const Words&) {
              session.chat.say("Goals: " + std::to_string(session.journal.doneCount()) + " of " + std::to_string(goals().size()) +
                               ". Press J to see them.");
              return true;
          } },
    } };
    return table;
}

const Command* findCommand(std::string_view name)
{
    for (const Command& command : commands())
        if (command.name == name)
            return &command;
    return nullptr;
}

bool help(Session& session, const Words& words)
{
    if (words.size() > 1) {
        const Command* command = findCommand(words[1].starts_with('/') ? std::string_view(words[1]).substr(1) : std::string_view(words[1]));
        if (!command)
            return bad(session, "There is no command called " + words[1] + ".");
        session.chat.say(std::string(command->usage) + " - " + std::string(command->about));
        return true;
    }
    std::vector<std::string> names;
    for (const Command& command : commands())
        names.push_back("/" + std::string(command.name));
    session.chat.say("Commands: " + joined(names));
    session.chat.say("Type /help and a name to learn more. Tab completes words.", Tone::Quiet);
    return true;
}
}

void runCommand(Session& session, std::string_view line)
{
    const Words words = wordsOf(line.starts_with('/') ? line.substr(1) : line);
    if (words.empty())
        return;
    const Command* command = findCommand(words[0]);
    if (!command) {
        session.chat.say("Unknown command: /" + words[0] + ". Try /help.", Tone::Bad);
        return;
    }
    if (!command->open && !session.rules.commands && !session.creative()) {
        session.chat.say("Commands are turned off in this world.", Tone::Bad);
        return;
    }
    if (!command->run(session, words))
        session.chat.say("Usage: " + std::string(command->usage), Tone::Bad);
}

std::vector<std::string> completeCommand(const Session& session, std::string_view line)
{
    std::vector<std::string> matches;
    if (!line.starts_with('/'))
        return matches;
    const std::vector<std::string_view> parts = splitText(line.substr(1), ' ');
    const std::string last = lower(parts.back());
    std::vector<std::string> options;
    if (parts.size() == 1) {
        for (const Command& command : commands())
            options.emplace_back(command.name);
    } else if (const Command* command = findCommand(lower(parts[0])); command && command->suggest) {
        options = command->suggest(session, parts.size() - 1);
    }
    for (std::string& option : options)
        if (option.starts_with(last))
            matches.push_back(option);
    if (!last.empty())
        for (std::string& option : options)
            if (!option.starts_with(last) && option.find(last) != std::string::npos)
                matches.push_back(option);
    return matches;
}
}

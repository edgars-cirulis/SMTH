#include "WorldLibrary.hpp"

#include "engine/core/Log.hpp"
#include "engine/voxel/LegacyWorldImport.hpp"
#include "engine/voxel/WorldGenerator.hpp"
#include "engine/voxel/WorldSave.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include <algorithm>
#include <cctype>
#include <ctime>
#include <exception>
#include <stdexcept>

namespace Game {
namespace {
namespace fs = std::filesystem;
using Engine::Voxel::LevelData;
using Engine::Voxel::WorldStorage;

std::string folderNameFor(const std::string& name)
{
    std::string clean;
    for (const char c : name) {
        const auto byte = static_cast<unsigned char>(c);
        if (byte < 128 && std::isalnum(byte))
            clean.push_back(static_cast<char>(std::tolower(byte)));
        else if (!clean.empty() && clean.back() != '_')
            clean.push_back('_');
    }
    while (!clean.empty() && clean.back() == '_')
        clean.pop_back();
    if (clean.size() > 40)
        clean.resize(40);
    return "world_" + (clean.empty() ? std::string("new") : clean);
}
}

std::vector<WorldEntry> WorldLibrary::list() const
{
    std::vector<WorldEntry> entries;
    std::error_code error;
    for (const fs::directory_entry& item : fs::directory_iterator(root, error)) {
        std::error_code ignored;
        if (!item.is_directory(ignored) || item.path().filename().string().starts_with('.'))
            continue;
        const WorldStorage storage(item.path());
        if (!storage.hasLevelFiles())
            continue;
        const std::optional<LevelData> level = storage.readLevel();
        WorldEntry entry;
        entry.folder = item.path();
        if (level) {
            const SavedGame game = decodeGame(level->game);
            entry.rules = game.rules;
            if (level->game.empty())
                entry.rules.name = item.path().filename() == "world" ? "My World" : item.path().filename().string();
            entry.seed = level->seed;
            entry.lastPlayed = level->lastPlayed;
            entry.playSeconds = game.statistics.playSeconds;
            entry.day = game.day;
            entry.playable = level->generatorVersion == Engine::Voxel::kGeneratorVersion;
        } else {
            entry.rules.name = item.path().filename().string();
            entry.playable = false;
        }
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const WorldEntry& a, const WorldEntry& b) { return a.lastPlayed > b.lastPlayed; });
    return entries;
}

fs::path WorldLibrary::create(WorldRules rules) const
{
    if (rules.seedText.find_first_not_of(' ') == std::string::npos)
        rules.seedText = randomSeedText();
    if (rules.hardcore) {
        rules.mode = GameMode::Survival;
        rules.difficulty = Difficulty::Hard;
        rules.commands = false;
        rules.keepInventory = false;
    }
    const std::string base = folderNameFor(rules.name);
    fs::path folder = root / base;
    std::error_code ignored;
    for (int number = 2; fs::exists(folder, ignored); ++number)
        folder = root / (base + "_" + std::to_string(number));

    SavedGame game;
    game.rules = rules;
    LevelData level;
    level.seed = seedFromText(rules.seedText);
    level.generatorVersion = Engine::Voxel::kGeneratorVersion;
    level.lastPlayed = static_cast<std::int64_t>(std::time(nullptr));
    level.game = encodeGame(game);
    WorldStorage storage(folder);
    storage.writeLevel(level);
    if (!storage.flush())
        throw std::runtime_error("The world could not be created: " + storage.lastError());
    return folder;
}

bool WorldLibrary::rename(const WorldEntry& entry, const std::string& name) const
{
    WorldStorage storage(entry.folder);
    std::optional<LevelData> level = storage.readLevel();
    if (!level)
        return false;
    SavedGame game = decodeGame(level->game);
    game.rules.name = name;
    level->game = encodeGame(game);
    storage.writeLevel(*level);
    return storage.flush();
}

bool WorldLibrary::remove(const WorldEntry& entry) const
{
    std::error_code error;
    if (entry.folder.empty() || !fs::equivalent(entry.folder.parent_path(), root, error) || error)
        return false;
    fs::remove_all(entry.folder, error);
    if (error)
        Engine::logWarning("{} could not be deleted: {}", entry.folder.string(), error.message());
    return !error;
}

void WorldLibrary::adoptLegacyFile(const fs::path& file) const
{
    using namespace Engine::Voxel;
    std::error_code ignored;
    const fs::path folder = root / "world";
    if (!fs::exists(file, ignored) || fs::exists(folder, ignored))
        return;
    const auto setAside = [&file](std::string_view ending) {
        fs::path kept = file.string() + std::string(ending);
        std::error_code failure;
        for (int attempt = 1; fs::exists(kept, failure); ++attempt)
            kept = file.string() + std::string(ending) + "." + std::to_string(attempt);
        fs::rename(file, kept, failure);
        return kept.string();
    };
    try {
        const std::optional<WorldSave> saved = loadWorldSave(file, kDefaultWorldSeed);
        if (!saved)
            return;
        WorldStorage storage(folder);
        const std::size_t columns = importLegacyWorld(saved->edits, kDefaultWorldSeed, storage);
        LevelData level;
        level.seed = kDefaultWorldSeed;
        level.generatorVersion = kGeneratorVersion;
        level.lastPlayed = static_cast<std::int64_t>(std::time(nullptr));
        level.player = saved->player;
        storage.writeLevel(level);
        if (!storage.flush())
            throw std::runtime_error(storage.lastError());
        Engine::logWarning("{} was converted: {} changed chunk columns now live in {}. The original is kept as {}.", file.string(), columns,
                           folder.string(), setAside(".imported"));
    } catch (const OutdatedWorldSave&) {
        Engine::logWarning("{} was made for older terrain; it is kept as {}.", file.string(), setAside(".old"));
    } catch (const std::exception& problem) {
        Engine::logWarning("{}; it is kept as {}.", problem.what(), setAside(".damaged"));
    }
}
}

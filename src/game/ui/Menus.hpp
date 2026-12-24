#pragma once

#include "Ui.hpp"
#include "engine/core/Settings.hpp"
#include "game/world/WorldLibrary.hpp"

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace Game {
class Session;

enum class Page : std::uint8_t { None, Title, Worlds, Create, Rename, Delete, Options, Pause, Death, Goals };

struct MenuResult {
    enum class Kind : std::uint8_t { None, Play, Leave, Quit, Resume, Respawn, SettingsChanged, SettingsClosed };
    Kind kind = Kind::None;
    std::filesystem::path folder;
};

class Menus {
   public:
    explicit Menus(const WorldLibrary& library) : library(library) {}

    void show(Page wanted);
    Page page() const noexcept { return current; }
    void message(std::string text) { problem = std::move(text); }
    void refresh() { worlds = library.list(); }

    MenuResult draw(Ui& ui, Session* session, Engine::GraphicsSettings& settings);

   private:
    MenuResult title(Ui& ui);
    MenuResult worldList(Ui& ui);
    MenuResult create(Ui& ui);
    MenuResult rename(Ui& ui);
    MenuResult confirmDelete(Ui& ui);
    MenuResult options(Ui& ui, Engine::GraphicsSettings& settings, bool playing);
    MenuResult pause(Ui& ui, Session& session);
    MenuResult death(Ui& ui, Session& session);
    MenuResult goalList(Ui& ui, const Session& session);
    void backdropShade(Ui& ui) const;
    void showProblem(Ui& ui);

    const WorldLibrary& library;
    Page current = Page::Title;
    Page optionsReturn = Page::Title;
    std::vector<WorldEntry> worlds;
    std::size_t chosen = 0;
    int offset = 0;
    WorldRules draft;
    std::string newName;
    std::size_t optionsTab = 0;
    std::string problem;
};

void drawLoading(Ui& ui, std::string_view name, float share);
}

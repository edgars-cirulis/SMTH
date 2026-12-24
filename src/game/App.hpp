#pragma once

#include "Backdrop.hpp"
#include "GameAudio.hpp"
#include "Session.hpp"
#include "engine/core/Settings.hpp"
#include "engine/gfx/Renderer.hpp"
#include "engine/gfx/VulkanContext.hpp"
#include "engine/platform/Input.hpp"
#include "engine/platform/Window.hpp"
#include "engine/render/FrameStats.hpp"
#include "engine/render/InterfaceAssets.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "ui/GameHud.hpp"
#include "ui/JournalScreen.hpp"
#include "ui/Menus.hpp"
#include "ui/PackScreen.hpp"
#include "world/WorldLibrary.hpp"

#include <chrono>
#include <filesystem>
#include <memory>
#include <optional>
#include <string>

namespace Game {
class App {
   public:
    App();
    ~App();

    App(const App&) = delete;
    App& operator=(const App&) = delete;

    void run();

   private:
    static Engine::GraphicsSettings readSettings();
    void buildRenderer();
    void enterWorld(const std::filesystem::path& folder);
    void leaveWorld();
    void beginSettling(std::string title);
    void settle(float seconds);
    bool menuOpen() const;
    void handleKeys(float seconds);
    void handleGameKey(int key);
    void openChat(std::string text);
    void chatKeys(Ui& ui);
    Controls readControls() const;
    UiInput readInterface() const;
    void drawInterface(float seconds);
    void follow(const MenuResult& result);
    void applyLiveSettings();
    bool mayChangeWorld() const;
    Engine::Render::RenderScene buildScene(float timeSeconds);
    Engine::Render::OverlayRequest diagnostics() const;

    Engine::GraphicsSettings settings = readSettings();
    Engine::GraphicsSettings builtSettings = settings;
    Engine::Platform::Window window{ 1280, 720, "ARKVION — A Universe Without Limits" };
    Engine::Platform::Input input{ window.handle() };
    Engine::Gfx::VulkanContext vulkan{ window, settings };
    Engine::Render::Font font = Engine::Render::Font::load("interface/letters.font");
    Engine::Voxel::ChunkManager world;
    std::optional<Engine::Gfx::Renderer> renderer;
    WorldLibrary library{ "saves" };
    GameAudio audio{ { .all = settings.soundVolume, .weather = settings.weatherVolume } };

    Backdrop backdrop;
    std::unique_ptr<Session> session;
    Ui ui{ font };
    Menus menus{ library };
    PackScreen pack;
    JournalScreen journal;
    ChatBox chat;

    struct Settling {
        std::string title;
        float seconds = 0.0f;
        float share = 0.0f;
    };
    std::optional<Settling> settling;
    std::optional<std::filesystem::path> pendingWorld;
    bool pendingShown = false;

    Engine::Render::FrameStats frameStats;
    bool showOverlay = false;
    bool timePaused = false;
    bool quitting = false;
    bool swallowTyped = false;
    float hintSeconds = 0.0f;
};
}

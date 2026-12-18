#pragma once

#include "Player.hpp"
#include "engine/core/Settings.hpp"
#include "engine/gfx/Renderer.hpp"
#include "engine/gfx/VulkanContext.hpp"
#include "engine/platform/Input.hpp"
#include "engine/platform/KeyPress.hpp"
#include "engine/platform/Window.hpp"
#include "engine/render/FrameStats.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/Raycast.hpp"

#include <chrono>
#include <optional>

namespace Game {

// Creates the window, world and renderer and runs the main loop: the player is
// simulated in ticks of 1/20 s, rendered with interpolation.
class App {
   public:
    App();
    void run();

   private:
    MoveInput readMoveInput() const;
    void handleToggleKeys();
    // Moves the clock on, including the keys that scrub it.
    void advanceTime(float frameSeconds);
    // The block under the crosshair, within reach.
    std::optional<Engine::Voxel::RayHit> findTarget(const Pose& pose) const;
    // Breaks or places a block if a mouse button was clicked.
    void editBlocks(const Engine::Voxel::RayHit& target, float frameSeconds);
    // Writes the edits to disk if there are new ones. Failures are reported
    // and retried later.
    void saveEdits();
    Engine::Render::RenderScene buildScene(const Pose& pose, float timeSeconds) const;

    // Reads settings.ini and reports what it could not understand.
    static Engine::GraphicsSettings readSettings();

    // Construction order matters; destruction runs in reverse.
    Engine::Platform::Window window{ 1280, 720, "CSOS — Voxel Engine" };
    Engine::Platform::Input input{ window.handle() };
    Engine::GraphicsSettings settings = readSettings();
    Engine::Gfx::VulkanContext vulkan{ window, settings };
    Engine::Voxel::ChunkManager world;
    std::optional<Engine::Gfx::Renderer> renderer;  // Needs the world filled first.

    Player player;
    float fovScale = 1.0f;  // Above 1 while sprinting.
    Engine::Render::FrameStats frameStats;
    Engine::Platform::KeyPress overlayKey;
    Engine::Platform::KeyPress debugViewKey;
    Engine::Platform::KeyPress pauseTimeKey;
    Engine::Render::DebugView debugView = Engine::Render::DebugView::Off;
    bool showOverlay = true;

    // 0..24: 6 is sunrise, 12 noon, 18 sunset.
    float timeOfDayHours = 9.5f;
    bool timePaused = false;

    Engine::Render::HudState hud;
    float breakCooldown = 0.0f;  // While a mouse button is held, edits repeat.
    float placeCooldown = 0.0f;
    std::uint64_t savedEditCount = 0;
    std::chrono::steady_clock::time_point lastSaveAttempt{};
};

}  // namespace Game

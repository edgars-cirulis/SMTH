#pragma once

#include "Player.hpp"
#include "engine/gfx/Renderer.hpp"
#include "engine/gfx/VulkanContext.hpp"
#include "engine/platform/Input.hpp"
#include "engine/platform/KeyPress.hpp"
#include "engine/platform/Window.hpp"
#include "engine/render/FrameStats.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <optional>

namespace Game {

// Creates the window, world and renderer and runs the main loop: a fixed-step
// simulation, rendered with interpolation.
class App {
   public:
    App();
    void run();

   private:
    MoveInput readMoveInput() const;
    void handleToggleKeys();
    Engine::Render::RenderScene buildScene(const Pose& pose, float timeSeconds) const;

    // Construction order matters; destruction runs in reverse.
    Engine::Platform::Window window{ 1280, 720, "CSOS — Voxel Engine" };
    Engine::Platform::Input input{ window.handle() };
    Engine::Gfx::VulkanContext vulkan{ window };
    Engine::Voxel::ChunkManager world;
    std::optional<Engine::Gfx::Renderer> renderer;  // Needs the world filled first.

    Player player;
    Engine::Render::FrameStats frameStats;
    Engine::Platform::KeyPress overlayKey;
    Engine::Platform::KeyPress debugViewKey;
    Engine::Render::DebugView debugView = Engine::Render::DebugView::Off;
    bool showOverlay = true;
};

}  // namespace Game

#pragma once

#include "Player.hpp"
#include "engine/core/Settings.hpp"
#include "engine/gfx/Renderer.hpp"
#include "engine/gfx/VulkanContext.hpp"
#include "engine/platform/Input.hpp"
#include "engine/platform/KeyPress.hpp"
#include "engine/platform/Window.hpp"
#include "engine/render/AvatarAnimator.hpp"
#include "engine/render/FrameStats.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/render/Weather.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/GravityBlocks.hpp"
#include "engine/voxel/Raycast.hpp"
#include "engine/voxel/WorldGenerator.hpp"
#include "engine/voxel/WorldStorage.hpp"

#include <chrono>
#include <filesystem>
#include <optional>

namespace Game {
enum class CameraMode { FirstPerson, ThirdPersonBack, ThirdPersonFront };

struct FrameView {
    Pose eye;
    Pose camera;
    glm::dvec3 feet{ 0.0 };
};

class App {
   public:
    App();
    ~App();
    void run();

   private:
    MoveInput readMoveInput() const;
    void handleToggleKeys();
    void advanceTime(float frameSeconds);
    std::optional<Engine::Voxel::RayHit> findTarget(const Pose& pose) const;
    bool editBlocks(const Engine::Voxel::RayHit& target, float frameSeconds);
    void pickBlock(const Engine::Voxel::RayHit& target);
    void updateWeather(const Pose& pose, float frameSeconds);
    void setInventoryOpen(bool open);
    void handleInventoryClick();
    bool playerHasGround() const;
    std::optional<Engine::Voxel::PlayerState> openWorld();
    static Engine::Voxel::LevelData levelFor(const std::optional<Engine::Voxel::PlayerState>& player);
    static std::filesystem::path unusedName(const std::filesystem::path& wanted);
    void saveEdits(bool finish = false);
    Engine::Voxel::PlayerState playerState() const;
    bool playerNeedsSave(const Engine::Voxel::PlayerState& now, bool finish) const;
    Pose cameraPose(const Pose& eye) const;
    void updateAvatar(const Pose& eye, const glm::dvec3& feet, float frameSeconds);
    Engine::Render::RenderScene buildScene(const FrameView& view,
                                           float timeSeconds,
                                           const std::optional<Engine::Voxel::RayHit>& target) const;

    static Engine::GraphicsSettings readSettings();

    Engine::Platform::Window window{ 1280, 720, "ARKVION — A Universe Without Limits" };
    Engine::Platform::Input input{ window.handle() };
    Engine::GraphicsSettings settings = readSettings();
    Engine::Gfx::VulkanContext vulkan{ window, settings };
    Engine::Voxel::WorldStorage storage{ "saves/world" };
    Engine::Voxel::ChunkManager world;
    std::optional<Engine::Gfx::Renderer> renderer;

    Player player;
    CameraMode cameraMode = CameraMode::FirstPerson;
    Engine::Render::AvatarAnimator avatarAnimator;
    float avatarSky = 1.0f;
    float avatarBlock = 0.0f;
    float fovScale = 1.0f;
    Engine::Render::FrameStats frameStats;
    Engine::Platform::KeyPress overlayKey;
    Engine::Platform::KeyPress debugViewKey;
    Engine::Platform::KeyPress caveCullingKey;
    Engine::Platform::KeyPress pauseTimeKey;
    Engine::Platform::KeyPress inventoryKey;
    Engine::Platform::KeyPress weatherKey;
    Engine::Platform::KeyPress cameraKey;
    Engine::Render::DebugView debugView = Engine::Render::DebugView::Off;
    bool caveCulling = settings.caveCulling;
    bool showOverlay = true;

    float timeOfDayHours = 9.5f;
    bool timePaused = false;

    Engine::Render::Weather weather{ Engine::Voxel::kDefaultWorldSeed, settings.weather };
    float airTemperature = 0.1f;
    float airHumidity = 0.0f;
    float cameraSky = 1.0f;
    float climateAge = 1.0e9f;
    float sampledTemperature = 0.1f;
    float sampledHumidity = 0.0f;

    Engine::Render::HudState hud;
    Engine::Voxel::GravityBlocks gravity;
    Engine::Voxel::FluidSimulation fluids;
    bool inventoryOpen = false;
    float breakCooldown = 0.0f;
    float placeCooldown = 0.0f;
    std::optional<Engine::Voxel::PlayerState> savedPlayer;
    std::chrono::steady_clock::time_point lastSaveAttempt;
};
}

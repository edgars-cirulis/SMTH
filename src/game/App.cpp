#include "App.hpp"

#include "engine/core/Log.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>

namespace Game {

namespace {

constexpr float kStepSeconds = 1.0f / 128.0f;
// A longer stall is dropped instead of being caught up.
constexpr int kMaxStepsPerFrame = 8;
constexpr float kMaxFrameSeconds = 0.25f;

// Look from the spawn towards the crypt.
constexpr float kSpawnYaw = -0.65f;
constexpr float kSpawnPitch = -0.08f;

Engine::Render::Sun daylight()
{
    return { .direction = glm::normalize(glm::vec3(0.35f, 0.85f, 0.15f)), .intensity = 2.6f, .color = glm::vec3(1.0f, 0.94f, 0.84f) };
}
constexpr float kExposure = 0.88f;

}  // namespace

App::App()
{
    const Engine::Voxel::StarterWorldStats stats = world.initializeStarterWorld();
    // Make the starting area renderable without generating anything further out.
    world.updateStreaming({ 0, 0, 0 }, 2, 0);
    renderer.emplace(vulkan, world);

    // Eyes 1.62 above the top face of the ground block.
    player.spawn({ stats.spawnX, stats.spawnGroundY + 2.62, stats.spawnZ }, kSpawnYaw, kSpawnPitch);

    Engine::logInfo("World ready: {} chunks, {} blocks, {} trees, {} crypt blocks at Y={}, {} mesh workers", stats.chunks, stats.blocks,
                    stats.overworld.treesCreated, stats.cryptBlocksPlaced, stats.cryptFloorY, world.workerCount());
}

MoveInput App::readMoveInput() const
{
    return { .forward = input.keyDown(GLFW_KEY_W),
             .back = input.keyDown(GLFW_KEY_S),
             .left = input.keyDown(GLFW_KEY_A),
             .right = input.keyDown(GLFW_KEY_D),
             .jump = input.keyDown(GLFW_KEY_SPACE),
             .sprint = input.keyDown(GLFW_KEY_LEFT_SHIFT) || input.keyDown(GLFW_KEY_RIGHT_SHIFT) };
}

void App::handleToggleKeys()
{
    if (overlayKey(input.keyDown(GLFW_KEY_F3)))
        showOverlay = !showOverlay;
    // Normal, cascade colours, raw sun shadow.
    if (debugViewKey(input.keyDown(GLFW_KEY_F8)))
        debugView = static_cast<Engine::Render::DebugView>((static_cast<unsigned>(debugView) + 1u) % 3u);
}

void App::run()
{
    using Clock = std::chrono::steady_clock;
    const Player::SolidQuery isSolid = [this](int x, int y, int z) { return world.isSolidBlock(x, y, z); };

    Pose previousPose = player.pose();
    float accumulator = 0.0f;
    // Collected until a simulation step can consume it.
    double lookX = 0.0;
    double lookY = 0.0;
    const Clock::time_point start = Clock::now();
    Clock::time_point previousFrame = start;

    while (!window.shouldClose()) {
        window.pollEvents();

        const Clock::time_point now = Clock::now();
        const float frameSeconds = std::max(std::chrono::duration<float>(now - previousFrame).count(), 0.0f);
        previousFrame = now;
        frameStats.add(frameSeconds);  // The real duration, so that hitches show.

        input.update();
        handleToggleKeys();
        lookX += input.mouseDx();
        lookY += input.mouseDy();

        accumulator = std::min(accumulator + std::min(frameSeconds, kMaxFrameSeconds), kStepSeconds * kMaxStepsPerFrame);
        MoveInput move = readMoveInput();
        while (accumulator >= kStepSeconds) {
            move.lookX = lookX;
            move.lookY = lookY;
            lookX = lookY = 0.0;

            previousPose = player.pose();
            player.update(move, kStepSeconds, isSolid);
            accumulator -= kStepSeconds;
        }

        vulkan.updateSwapchain();
        const Pose pose = interpolate(previousPose, player.pose(), accumulator / kStepSeconds);
        renderer->drawFrame(buildScene(pose, std::chrono::duration<float>(now - start).count()));
    }
}

Engine::Render::RenderScene App::buildScene(const Pose& pose, float timeSeconds) const
{
    using namespace Engine::Voxel;
    const VkExtent2D extent = vulkan.extent();
    const float aspect = extent.height > 0 ? float(extent.width) / float(extent.height) : 1.0f;

    Engine::Render::RenderScene scene;
    scene.originChunk = { floorDiv(static_cast<int>(std::floor(pose.position.x)), ChunkSize), 0,
                          floorDiv(static_cast<int>(std::floor(pose.position.z)), ChunkSize) };
    const glm::dvec3 origin = glm::dvec3(scene.originChunk.x, 0, scene.originChunk.z) * static_cast<double>(ChunkSize);

    scene.camera = { .view = pose.viewMatrix(origin),
                     .proj = projectionMatrix(aspect),
                     .position = glm::vec3(pose.position - origin),
                     .forward = pose.forward(),
                     .right = pose.right(),
                     .up = pose.up(),
                     .fovRadians = glm::radians(kVerticalFovDegrees),
                     .aspect = aspect,
                     .nearPlane = kNearPlane,
                     .farPlane = kFarPlane };
    scene.sun = daylight();
    scene.exposure = kExposure;
    scene.timeSeconds = timeSeconds;
    scene.debugView = debugView;

    if (showOverlay) {
        const MoveInput keys = readMoveInput();
        scene.overlay = Engine::Render::OverlayRequest{
            .frames = frameStats,
            .player = { .position = pose.position,
                        .horizontalSpeed = player.horizontalSpeed(),
                        .verticalSpeed = player.verticalSpeed(),
                        .grounded = player.grounded(),
                        .inputFocused = input.windowFocused(),
                        .mouseCaptured = input.mouseCaptured(),
                        .keyForward = keys.forward,
                        .keyLeft = keys.left,
                        .keyBack = keys.back,
                        .keyRight = keys.right,
                        .keyJump = keys.jump,
                        .keySprint = keys.sprint },
        };
    }
    return scene;
}

}  // namespace Game

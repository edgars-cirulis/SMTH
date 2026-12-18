#include "App.hpp"

#include "engine/core/Log.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/render/Hud.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/WorldSave.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <exception>
#include <filesystem>
#include <functional>

namespace Game {

namespace {

// The player is simulated 20 times per second, like Minecraft.
constexpr float kTickSeconds = Player::kTickSeconds;
// A longer stall is dropped instead of being caught up.
constexpr int kMaxTicksPerFrame = 5;
constexpr float kMaxFrameSeconds = 0.25f;
// Sprinting widens the view a little, and it eases in and out.
constexpr float kSprintFovFactor = 1.10f;
constexpr float kFovResponse = 10.0f;
// Holding C narrows the view to this share, and slows the mouse to match.
constexpr float kZoomFactor = 0.22f;

// Look from the spawn towards the crypt.
constexpr float kSpawnYaw = -0.65f;
constexpr float kSpawnPitch = -0.08f;

// A full day lasts this long; the [ and ] keys move the clock much faster.
constexpr float kDaySeconds = 20.0f * 60.0f;
constexpr float kScrubHoursPerSecond = 3.0f;
constexpr float kExposure = 0.88f;

constexpr double kReach = 6.0;
// Holding a mouse button repeats the edit: first after the delay, then at the interval.
constexpr float kRepeatDelaySeconds = 0.30f;
constexpr float kRepeatIntervalSeconds = 0.18f;
// Next to the executable, like the shaders and assets.
constexpr const char* kSaveFile = "world.sav";
constexpr const char* kSettingsFile = "settings.ini";
constexpr auto kAutosaveInterval = std::chrono::seconds(5);

namespace Blocks = Engine::Voxel::Blocks;
// Keys 1 to 9.
constexpr std::array<Engine::Voxel::BlockId, Engine::Render::kHotbarSlots> kHotbar{
    Blocks::Grass, Blocks::Dirt,   Blocks::Stone, Blocks::Cobblestone, Blocks::Brick,
    Blocks::Wood,  Blocks::Leaves, Blocks::Sand,  Blocks::Glowstone,
};

}  // namespace

Engine::GraphicsSettings App::readSettings()
{
    const Engine::SettingsParseResult result = Engine::loadSettingsFile(kSettingsFile);
    for (const std::string& warning : result.warnings)
        std::fprintf(stderr, "%s\n", warning.c_str());
    return result.settings;
}

App::App()
{
    std::optional<Engine::Voxel::WorldEdits> saved;
    try {
        saved = Engine::Voxel::loadWorld(kSaveFile, Engine::Voxel::kDefaultWorldSeed);
    } catch (const Engine::Voxel::OutdatedWorldSave&) {
        // The terrain changed since that world was saved, so its edits no longer fit. Keep the file.
        const std::filesystem::path backup = std::string(kSaveFile) + ".old";
        std::filesystem::rename(kSaveFile, backup);
        std::fprintf(stderr, "%s was made for older terrain; it is kept as %s and a new world is started.\n", kSaveFile,
                     backup.string().c_str());
    }
    if (saved)
        Engine::logInfo("Loaded {} changed blocks from {}", saved->size(), kSaveFile);
    const Engine::Voxel::StarterWorldStats stats =
        world.initializeStarterWorld(Engine::Voxel::kDefaultWorldSeed, saved ? std::move(*saved) : Engine::Voxel::WorldEdits{});
    // Make the starting area renderable without generating anything further out.
    world.updateStreaming({ Engine::Voxel::floorDiv(stats.spawnX, Engine::Voxel::ChunkSize), 0,
                            Engine::Voxel::floorDiv(stats.spawnZ, Engine::Voxel::ChunkSize) },
                          2, 0);
    renderer.emplace(vulkan, world, settings);

    // Eyes 1.62 above the top face of the ground block.
    player.spawn({ stats.spawnX, stats.spawnGroundY + 2.62, stats.spawnZ }, kSpawnYaw, kSpawnPitch);
    player.unstick([this](int x, int y, int z) { return world.isSolidBlock(x, y, z); });
    hud.hotbar = kHotbar;

    Engine::logInfo("World ready: {} chunks, {} blocks, {} trees, {} crypt blocks at Y={}, {} mesh workers", stats.chunks, stats.blocks,
                    stats.overworld.treesCreated, stats.cryptBlocksPlaced, stats.cryptFloorY, world.workerCount());
}

App::~App()
{
    // Never leaves a write running behind the world it describes.
    try {
        saveEdits(true);
    } catch (...) {
    }
}

MoveInput App::readMoveInput() const
{
    // With the mouse released (Escape, or a menu) the keys belong to the desktop, not to the player.
    if (!input.mouseCaptured())
        return {};
    return { .forward = input.keyDown(GLFW_KEY_W),
             .back = input.keyDown(GLFW_KEY_S),
             .left = input.keyDown(GLFW_KEY_A),
             .right = input.keyDown(GLFW_KEY_D),
             .jump = input.keyDown(GLFW_KEY_SPACE),
             .sneak = input.keyDown(GLFW_KEY_LEFT_SHIFT) || input.keyDown(GLFW_KEY_RIGHT_SHIFT),
             .sprint = input.keyDown(GLFW_KEY_LEFT_CONTROL) || input.keyDown(GLFW_KEY_RIGHT_CONTROL) };
}

void App::advanceTime(float frameSeconds)
{
    if (!timePaused)
        timeOfDayHours += frameSeconds * (Engine::Render::kHoursPerDay / kDaySeconds);
    if (input.keyDown(GLFW_KEY_RIGHT_BRACKET))
        timeOfDayHours += frameSeconds * kScrubHoursPerSecond;
    if (input.keyDown(GLFW_KEY_LEFT_BRACKET))
        timeOfDayHours -= frameSeconds * kScrubHoursPerSecond;
    timeOfDayHours -= Engine::Render::kHoursPerDay * std::floor(timeOfDayHours / Engine::Render::kHoursPerDay);
}

void App::handleToggleKeys()
{
    if (pauseTimeKey(input.keyDown(GLFW_KEY_P)))
        timePaused = !timePaused;
    if (overlayKey(input.keyDown(GLFW_KEY_F3)))
        showOverlay = !showOverlay;
    if (inventoryKey(input.keyDown(GLFW_KEY_E)))
        setInventoryOpen(!inventoryOpen);
    else if (inventoryOpen && input.escapePressed())
        setInventoryOpen(false);
    // Normal, cascade colours, raw sun shadow.
    if (debugViewKey(input.keyDown(GLFW_KEY_F8)))
        debugView = static_cast<Engine::Render::DebugView>((static_cast<unsigned>(debugView) + 1u) % 3u);
}

std::optional<Engine::Voxel::RayHit> App::findTarget(const Pose& pose) const
{
    const glm::dvec3 direction{ pose.forward() };
    return Engine::Voxel::raycast({ pose.position.x, pose.position.y, pose.position.z }, { direction.x, direction.y, direction.z }, kReach,
                                  [this](int x, int y, int z) {
                                      // Water is not aimed at: the block under it is.
                                      const Engine::Voxel::BlockId id = world.getBlock(x, y, z);
                                      return id != Engine::Voxel::Air && !Engine::Voxel::isWater(id);
                                  });
}

bool App::editBlocks(const Engine::Voxel::RayHit& target, float frameSeconds)
{
    using namespace Engine::Voxel;
    breakCooldown -= frameSeconds;
    placeCooldown -= frameSeconds;
    const bool breakNow = input.primaryClicked() || (input.primaryHeld() && breakCooldown <= 0.0f);
    const bool placeNow = input.secondaryClicked() || (input.secondaryHeld() && placeCooldown <= 0.0f);
    if (breakNow) {
        breakCooldown = input.primaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        // The bottom layer stays, so that nobody falls out of the world.
        if (target.block.y > WorldMinY && world.setBlock(target.block.x, target.block.y, target.block.z, Air))
            return true;
    } else if (placeNow && target.normal != Int3{}) {
        placeCooldown = input.secondaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        const Int3 cell{ target.block.x + target.normal.x, target.block.y + target.normal.y, target.block.z + target.normal.z };
        const BlockId current = world.getBlock(cell.x, cell.y, cell.z);
        // Water gives way to what is placed in it.
        if ((current == Air || isWater(current)) && !player.occupies(cell) &&
            world.setBlock(cell.x, cell.y, cell.z, hud.hotbar[hud.selected]))
            return true;
    }
    return false;
}

void App::pickBlock(const Engine::Voxel::RayHit& target)
{
    const Engine::Voxel::BlockId id = world.getBlock(target.block.x, target.block.y, target.block.z);
    const auto& creative = Engine::Voxel::kCreativeBlocks;
    if (std::find(creative.begin(), creative.end(), id) == creative.end())
        return;
    // The block is in the hotbar already: go to its slot. Otherwise it replaces the one in the selected slot.
    if (const auto found = std::find(hud.hotbar.begin(), hud.hotbar.end(), id); found != hud.hotbar.end())
        hud.selected = static_cast<std::size_t>(found - hud.hotbar.begin());
    else
        hud.hotbar[hud.selected] = id;
}

void App::setInventoryOpen(bool open)
{
    inventoryOpen = open;
    hud.inventoryOpen = open;
    input.setMenuOpen(open);
}

void App::handleInventoryClick()
{
    const VkExtent2D extent = vulkan.extent();
    const float x = static_cast<float>(input.cursorX());
    const float y = static_cast<float>(input.cursorY());
    if (const auto slot = Engine::Render::hotbarSlotAt(x, y, extent.width, extent.height)) {
        hud.selected = *slot;
    } else if (const auto block = Engine::Render::inventorySlotAt(x, y, extent.width, extent.height)) {
        hud.hotbar[hud.selected] = Engine::Voxel::kCreativeBlocks[*block];
    }
}

bool App::playerHasGround() const
{
    const glm::dvec3& eyes = player.pose().position;
    return world.isColumnLoaded(Engine::Voxel::floorDiv(static_cast<int>(std::floor(eyes.x)), Engine::Voxel::ChunkSize),
                                Engine::Voxel::floorDiv(static_cast<int>(std::floor(eyes.z)), Engine::Voxel::ChunkSize));
}

void App::saveEdits(bool finish)
{
    using Clock = std::chrono::steady_clock;
    // The write that is running: wait for it when leaving, otherwise look again next frame.
    if (pendingSave.valid()) {
        if (!finish && pendingSave.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
            return;
        try {
            pendingSave.get();
            savedEditCount = pendingSaveCount;
            hud.saveFailed = false;
        } catch (const std::exception& error) {
            std::fprintf(stderr, "Could not save the world: %s\n", error.what());
            hud.saveFailed = true;
        }
    }

    if (world.editCount() == savedEditCount)
        return;
    if (!finish && Clock::now() - lastSaveAttempt < kAutosaveInterval)
        return;
    lastSaveAttempt = Clock::now();

    // Encoding is quick and happens here, with the world standing still; the slow part is the disk.
    Engine::Voxel::ChunkManager::EncodedEdits encoded = world.encodeEdits(Engine::Voxel::kDefaultWorldSeed);
    pendingSaveCount = encoded.editCount;
    pendingSave = std::async(std::launch::async, [data = std::move(encoded.data)] { Engine::Voxel::writeWorldFile(kSaveFile, data); });
    if (finish) {
        try {
            pendingSave.get();
            savedEditCount = pendingSaveCount;
            hud.saveFailed = false;
        } catch (const std::exception& error) {
            std::fprintf(stderr, "Could not save the world: %s\n", error.what());
            hud.saveFailed = true;
        }
    }
}

void App::run()
{
    using Clock = std::chrono::steady_clock;
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    Player::Surroundings around;
    around.isSolid = [this](int x, int y, int z) { return world.isSolidBlock(x, y, z); };
    around.waterHeight = [blockAt](int x, int y, int z) { return Engine::Voxel::waterHeight(blockAt, x, y, z); };
    around.waterFlow = [blockAt](int x, int y, int z) { return Engine::Voxel::waterFlow(blockAt, x, y, z); };
    around.friction = [blockAt](int x, int y, int z) { return Engine::Voxel::blockDefinition(blockAt(x, y, z)).friction; };
    // Falling blocks wait for the player to move out of the way instead of landing inside them.
    const std::function<bool(Engine::Voxel::Int3)> playerIsThere = [this](Engine::Voxel::Int3 cell) { return player.occupies(cell); };

    float accumulator = 0.0f;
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
        advanceTime(std::min(frameSeconds, kMaxFrameSeconds));
        for (std::size_t slot = 0; slot < Engine::Render::kHotbarSlots; ++slot)
            if (input.keyDown(GLFW_KEY_1 + static_cast<int>(slot)))
                hud.selected = slot;
        // The wheel steps through the hotbar, wrapping around.
        if (const int notches = static_cast<int>(std::lround(input.scrollNotches())); notches != 0) {
            const int slots = static_cast<int>(Engine::Render::kHotbarSlots);
            hud.selected = static_cast<std::size_t>(((static_cast<int>(hud.selected) - notches) % slots + slots) % slots);
        }
        if (inventoryOpen) {
            hud.cursorX = static_cast<float>(input.cursorX());
            hud.cursorY = static_cast<float>(input.cursorY());
            if (input.menuClicked())
                handleInventoryClick();
        }

        // The view follows the mouse on every frame; only the body is simulated in ticks. Zoomed in, the mouse
        // moves the view less.
        const float lookScale = std::clamp(fovScale, kZoomFactor, 1.0f);
        player.look(input.mouseDx() * static_cast<double>(lookScale), input.mouseDy() * static_cast<double>(lookScale));

        // Without ground under it, in a chunk that has not arrived yet, the player would fall through the world.
        const bool hasGround = playerHasGround();
        hud.loading = !hasGround;
        accumulator = std::min(accumulator + std::min(frameSeconds, kMaxFrameSeconds), kTickSeconds * kMaxTicksPerFrame);
        const MoveInput move = readMoveInput();
        while (accumulator >= kTickSeconds) {
            if (hasGround)
                player.tick(move, around);
            // What changed since the last tick, by the player or by the simulations themselves, may need to fall
            // or flow.
            for (const Engine::Voxel::Int3 changed : world.takeChanges()) {
                gravity.notify(changed);
                fluids.notify(changed);
            }
            gravity.step(world, playerIsThere);
            fluids.step(world);
            accumulator -= kTickSeconds;
        }

        vulkan.updateSwapchain();
        const Pose pose = player.poseAt(accumulator / kTickSeconds);
        const bool zooming = input.mouseCaptured() && input.keyDown(GLFW_KEY_C);
        const float fovTarget = (player.sprinting() ? kSprintFovFactor : 1.0f) * (zooming ? kZoomFactor : 1.0f);
        fovScale += (fovTarget - fovScale) * std::min(1.0f, kFovResponse * frameSeconds);

        // Aim with the pose on screen; a click changes what is under the crosshair.
        std::optional<Engine::Voxel::RayHit> target;
        if (!inventoryOpen && hasGround) {
            target = findTarget(pose);
            if (target) {
                if (input.middleClicked())
                    pickBlock(*target);
                if (editBlocks(*target, frameSeconds))
                    target = findTarget(pose);  // The block that was aimed at may be gone.
            }
        }
        renderer->drawFrame(buildScene(pose, std::chrono::duration<float>(now - start).count(), target));

        saveEdits();
    }
    saveEdits(true);
}

Engine::Render::RenderScene App::buildScene(const Pose& pose, float timeSeconds, const std::optional<Engine::Voxel::RayHit>& target) const
{
    using namespace Engine::Voxel;
    const VkExtent2D extent = vulkan.extent();
    const float aspect = extent.height > 0 ? float(extent.width) / float(extent.height) : 1.0f;

    Engine::Render::RenderScene scene;
    scene.originChunk = { floorDiv(static_cast<int>(std::floor(pose.position.x)), ChunkSize), 0,
                          floorDiv(static_cast<int>(std::floor(pose.position.z)), ChunkSize) };
    const glm::dvec3 origin = glm::dvec3(scene.originChunk.x, 0, scene.originChunk.z) * static_cast<double>(ChunkSize);

    scene.camera = { .view = pose.viewMatrix(origin),
                     .proj = projectionMatrix(aspect, kVerticalFovDegrees * fovScale),
                     .position = glm::vec3(pose.position - origin),
                     .forward = pose.forward(),
                     .right = pose.right(),
                     .up = pose.up(),
                     .fovRadians = glm::radians(kVerticalFovDegrees * fovScale),
                     .aspect = aspect,
                     .nearPlane = kNearPlane,
                     .farPlane = kFarPlane };
    const Engine::Render::SkyState sky = Engine::Render::skyAtHour(timeOfDayHours);
    scene.sun = sky.light;
    scene.atmosphere = sky.atmosphere;
    // The eye is under the surface of the water, or just below it.
    {
        const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
        const double eyeLevel = pose.position.y - 1.0 / 9.0;
        const int eyeBlock = int(std::floor(eyeLevel));
        const double surface = double(eyeBlock) + Engine::Voxel::waterHeight(blockAt, int(std::floor(pose.position.x)), eyeBlock,
                                                                             int(std::floor(pose.position.z)));
        scene.atmosphere.underwater = surface > eyeLevel ? 1.0f : 0.0f;
    }
    scene.exposure = kExposure;
    scene.timeSeconds = timeSeconds;
    scene.debugView = debugView;
    scene.hud = hud;
    if (target)
        scene.targetBlock = target->block;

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
                        .keySneak = keys.sneak,
                        .keySprint = keys.sprint,
                        .flying = player.flying(),
                        .sneaking = player.sneaking(),
                        .sprinting = player.sprinting(),
                        .timeOfDayHours = timeOfDayHours },
        };
    }
    return scene;
}

}  // namespace Game

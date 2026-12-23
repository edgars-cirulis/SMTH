#include "App.hpp"

#include "engine/core/Log.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/render/Hud.hpp"
#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/LegacyWorldImport.hpp"
#include "engine/voxel/WorldGenerator.hpp"
#include "engine/voxel/WorldSave.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <limits>
#include <numbers>
#include <stdexcept>

namespace Game {
namespace {
constexpr float kTickSeconds = Player::kTickSeconds;
constexpr int kMaxTicksPerFrame = 5;
constexpr float kMaxFrameSeconds = 0.25f;
constexpr float kSprintFovFactor = 1.10f;
constexpr float kFovResponse = 10.0f;
constexpr float kZoomFactor = 0.22f;

constexpr float kSpawnYaw = -0.65f;
constexpr float kSpawnPitch = -0.08f;
constexpr int kReturnLoadRadius = 2;
constexpr double kSavePlayerDistance = 4.0;

constexpr float kDaySeconds = 20.0f * 60.0f;
constexpr float kScrubHoursPerSecond = 3.0f;
constexpr float kExposure = 0.88f;

constexpr double kReach = 6.0;
constexpr double kThirdPersonDistance = 3.6;
constexpr double kThirdPersonLift = 0.25;
constexpr double kCameraStep = 0.05;
constexpr double kCameraClearance = 0.22;
constexpr double kCameraMargin = 0.12;
constexpr float kRepeatDelaySeconds = 0.30f;
constexpr float kRepeatIntervalSeconds = 0.18f;
constexpr const char* kLegacySaveFile = "world.sav";
constexpr const char* kSettingsFile = "settings.ini";
constexpr auto kAutosaveInterval = std::chrono::seconds(5);
constexpr std::size_t kColumnsPerAutosave = 32;

namespace Blocks = Engine::Voxel::Blocks;
constexpr std::array<Engine::Voxel::BlockId, Engine::Render::kHotbarSlots> kHotbar{
    Blocks::Grass, Blocks::Dirt,   Blocks::Stone, Blocks::Cobblestone, Blocks::Brick,
    Blocks::Wood,  Blocks::Leaves, Blocks::Sand,  Blocks::Glowstone,
};
}

Engine::GraphicsSettings App::readSettings()
{
    const Engine::SettingsParseResult result = Engine::loadSettingsFile(kSettingsFile);
    for (const std::string& warning : result.warnings)
        std::fprintf(stderr, "%s\n", warning.c_str());
    return result.settings;
}

std::filesystem::path App::unusedName(const std::filesystem::path& wanted)
{
    std::error_code ignored;
    std::filesystem::path candidate = wanted;
    for (int attempt = 1; std::filesystem::exists(candidate, ignored); ++attempt)
        candidate = wanted.string() + "." + std::to_string(attempt);
    return candidate;
}

std::optional<Engine::Voxel::PlayerState> App::openWorld()
{
    namespace fs = std::filesystem;
    std::optional<Engine::Voxel::LevelData> level = storage.readLevel();
    if (!level && storage.hasLevelFiles())
        std::fprintf(stderr, "The level file in %s could not be read; the world continues with default settings.\n",
                     storage.directory().string().c_str());

    if (level && (level->generatorVersion != Engine::Voxel::kGeneratorVersion || level->seed != Engine::Voxel::kDefaultWorldSeed)) {
        const fs::path moved = unusedName(storage.directory().string() + ".outdated");
        fs::rename(storage.directory(), moved);
        std::fprintf(stderr, "%s was made for different terrain; it is kept as %s and a new world is started.\n",
                     storage.directory().string().c_str(), moved.string().c_str());
        return std::nullopt;
    }
    if (level || storage.hasLevelFiles())
        return level ? level->player : std::nullopt;

    const fs::path legacy = kLegacySaveFile;
    std::error_code ignored;
    if (!fs::exists(legacy, ignored))
        return std::nullopt;
    try {
        const std::optional<Engine::Voxel::WorldSave> saved = Engine::Voxel::loadWorldSave(legacy, Engine::Voxel::kDefaultWorldSeed);
        if (!saved)
            return std::nullopt;
        const std::size_t columns = Engine::Voxel::importLegacyWorld(saved->edits, Engine::Voxel::kDefaultWorldSeed, storage);
        storage.writeLevel(levelFor(saved->player));
        if (!storage.flush())
            throw std::runtime_error(storage.lastError());
        const fs::path kept = unusedName(legacy.string() + ".imported");
        fs::rename(legacy, kept);
        std::fprintf(stderr, "%s was converted: %zu changed chunk columns now live in %s. The original is kept as %s.\n",
                     legacy.string().c_str(), columns, storage.directory().string().c_str(), kept.string().c_str());
        return saved->player;
    } catch (const Engine::Voxel::OutdatedWorldSave&) {
        const fs::path kept = unusedName(legacy.string() + ".old");
        fs::rename(legacy, kept);
        std::fprintf(stderr, "%s was made for older terrain; it is kept as %s and a new world is started.\n", legacy.string().c_str(),
                     kept.string().c_str());
    } catch (const std::exception& problem) {
        const fs::path kept = unusedName(legacy.string() + ".damaged");
        fs::rename(legacy, kept);
        std::fprintf(stderr, "%s; it is kept as %s and a new world is started.\n", problem.what(), kept.string().c_str());
    }
    return std::nullopt;
}

Engine::Voxel::LevelData App::levelFor(const std::optional<Engine::Voxel::PlayerState>& player)
{
    Engine::Voxel::LevelData level;
    level.seed = Engine::Voxel::kDefaultWorldSeed;
    level.generatorVersion = Engine::Voxel::kGeneratorVersion;
    level.lastPlayed = static_cast<std::int64_t>(std::time(nullptr));
    level.player = player;
    return level;
}

App::App()
{
    const std::optional<Engine::Voxel::PlayerState> returning = openWorld();
    world.setStorage(&storage);
    const Engine::Voxel::StarterWorldStats stats = world.initializeStarterWorld(Engine::Voxel::kDefaultWorldSeed);
    hud.hotbar = kHotbar;

    if (returning) {
        const glm::dvec3 eyes{ returning->x, returning->y, returning->z };
        const Engine::Voxel::Int3 chunk{ Engine::Voxel::floorDiv(static_cast<int>(std::floor(eyes.x)), Engine::Voxel::ChunkSize), 0,
                                         Engine::Voxel::floorDiv(static_cast<int>(std::floor(eyes.z)), Engine::Voxel::ChunkSize) };
        world.loadAround(chunk, kReturnLoadRadius);
        player.spawn(eyes, returning->yaw, returning->pitch, returning->flying);
        timeOfDayHours = returning->timeOfDayHours;
        if (returning->hotbar.size() == hud.hotbar.size()) {
            std::copy(returning->hotbar.begin(), returning->hotbar.end(), hud.hotbar.begin());
            hud.selected = returning->selectedSlot;
        }
        savedPlayer = returning;
        Engine::logInfo("Back at {:.1f} {:.1f} {:.1f}", eyes.x, eyes.y, eyes.z);
    } else {
        world.updateStreaming({ Engine::Voxel::floorDiv(stats.spawnX, Engine::Voxel::ChunkSize), 0,
                                Engine::Voxel::floorDiv(stats.spawnZ, Engine::Voxel::ChunkSize) },
                              2, 0);
        player.spawn({ stats.spawnX, stats.spawnGroundY + 2.62, stats.spawnZ }, kSpawnYaw, kSpawnPitch);
    }
    renderer.emplace(vulkan, world, settings);
    avatarAnimator.reset(player.pose().yaw);
    player.unstick([this](int x, int y, int z) { return world.isSolidBlock(x, y, z); });

    Engine::logInfo("World ready: {} chunks, {} blocks, {} trees, {} crypt blocks at Y={}, {} mesh workers", stats.chunks, stats.blocks,
                    stats.overworld.treesCreated, stats.cryptBlocksPlaced, stats.cryptFloorY, world.workerCount());
}

App::~App()
{
    try {
        saveEdits(true);
    } catch (...) {
    }
}

MoveInput App::readMoveInput() const
{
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

void App::updateWeather(const Pose& pose, float frameSeconds)
{
    climateAge += frameSeconds;
    if (climateAge >= 0.25f) {
        climateAge = 0.0f;
        const Engine::Voxel::Climate climate =
            Engine::Voxel::terrainModel(world.overworldConfig())
                .climate(static_cast<int>(std::floor(pose.position.x)), static_cast<int>(std::floor(pose.position.z)));
        const float cooling = 0.004f * std::max(0.0f, static_cast<float>(pose.position.y) - 95.0f);
        sampledTemperature = climate.temperature - cooling;
        sampledHumidity = climate.humidity;
        switch (Engine::Voxel::precipitationOf(Engine::Voxel::biomeOfClimate(climate))) {
            case Engine::Voxel::Precipitation::Snow:
                sampledTemperature = std::min(sampledTemperature, -0.60f);
                sampledHumidity = std::max(sampledHumidity, 0.0f);
                break;
            case Engine::Voxel::Precipitation::None:
                sampledHumidity = std::min(sampledHumidity, -0.50f);
                break;
            case Engine::Voxel::Precipitation::Rain:
                break;
        }
    }
    const float follow = 1.0f - std::exp(-frameSeconds / 4.0f);
    airTemperature += (sampledTemperature - airTemperature) * follow;
    airHumidity += (sampledHumidity - airHumidity) * follow;
    weather.update(frameSeconds, airTemperature, airHumidity);

    const std::uint8_t light = world.getLight(static_cast<int>(std::floor(pose.position.x)), static_cast<int>(std::floor(pose.position.y)),
                                              static_cast<int>(std::floor(pose.position.z)));
    const float seen =
        light == Engine::Voxel::kUnknownLight ? 1.0f : float(Engine::Voxel::skyLightOf(light)) / float(Engine::Voxel::MaxLight);
    cameraSky += (seen - cameraSky) * (1.0f - std::exp(-frameSeconds / 0.7f));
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
    if (debugViewKey(input.keyDown(GLFW_KEY_F8)))
        debugView = static_cast<Engine::Render::DebugView>((static_cast<unsigned>(debugView) + 1u) % 3u);
    if (weatherKey(input.keyDown(GLFW_KEY_F6)))
        weather.cycleMode();
    if (caveCullingKey(input.keyDown(GLFW_KEY_F9)))
        caveCulling = !caveCulling;
    if (cameraKey(input.keyDown(GLFW_KEY_F5)))
        cameraMode = static_cast<CameraMode>((static_cast<int>(cameraMode) + 1) % 3);
}

Pose App::cameraPose(const Pose& eye) const
{
    if (cameraMode == CameraMode::FirstPerson)
        return eye;
    const bool front = cameraMode == CameraMode::ThirdPersonFront;
    Pose view = eye;
    if (front) {
        view.yaw = eye.yaw + std::numbers::pi_v<float>;
        view.pitch = -eye.pitch;
    }
    const glm::dvec3 away = glm::dvec3(front ? eye.forward() : -eye.forward());
    const glm::dvec3 wanted = glm::normalize(away + glm::dvec3(0.0, kThirdPersonLift / kThirdPersonDistance, 0.0));
    const auto blocked = [this](const glm::dvec3& at) {
        for (int corner = 0; corner < 8; ++corner) {
            const glm::dvec3 probe =
                at + glm::dvec3(corner & 1 ? kCameraClearance : -kCameraClearance, corner & 2 ? kCameraClearance : -kCameraClearance,
                                corner & 4 ? kCameraClearance : -kCameraClearance);
            if (world.isSolidBlock(static_cast<int>(std::floor(probe.x)), static_cast<int>(std::floor(probe.y)),
                                   static_cast<int>(std::floor(probe.z))))
                return true;
        }
        return false;
    };
    double distance = 0.0;
    while (distance + kCameraStep <= kThirdPersonDistance && !blocked(eye.position + wanted * (distance + kCameraStep)))
        distance += kCameraStep;
    view.position = eye.position + wanted * std::max(distance - kCameraMargin, 0.0);
    return view;
}

void App::updateAvatar(const Pose& eye, const glm::dvec3& feet, float frameSeconds)
{
    const glm::dvec3 chest = feet + glm::dvec3(0.0, 1.0, 0.0);
    const std::uint8_t light =
        world.getLight(static_cast<int>(std::floor(chest.x)), static_cast<int>(std::floor(chest.y)), static_cast<int>(std::floor(chest.z)));
    const float sky =
        light == Engine::Voxel::kUnknownLight ? 1.0f : float(Engine::Voxel::skyLightOf(light)) / float(Engine::Voxel::MaxLight);
    const float block =
        light == Engine::Voxel::kUnknownLight ? 0.0f : float(Engine::Voxel::blockLightOf(light)) / float(Engine::Voxel::MaxLight);
    const float follow = 1.0f - std::exp(-frameSeconds / 0.12f);
    avatarSky += (sky - avatarSky) * follow;
    avatarBlock += (block - avatarBlock) * follow;

    avatarAnimator.update(frameSeconds, { .velocity = player.velocityPerSecond(),
                                          .viewYaw = eye.yaw,
                                          .viewPitch = eye.pitch,
                                          .grounded = player.grounded(),
                                          .sneaking = player.sneaking(),
                                          .flying = player.flying(),
                                          .swimming = player.inWater(),
                                          .swimSprinting = player.swimSprinting() });
}

std::optional<Engine::Voxel::RayHit> App::findTarget(const Pose& pose) const
{
    const glm::dvec3 direction{ pose.forward() };
    return Engine::Voxel::raycast({ pose.position.x, pose.position.y, pose.position.z }, { direction.x, direction.y, direction.z }, kReach,
                                  [this](int x, int y, int z) {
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
    if (breakNow || placeNow)
        avatarAnimator.swing();
    if (breakNow) {
        breakCooldown = input.primaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        if (target.block.y > WorldMinY && world.setBlock(target.block.x, target.block.y, target.block.z, Air))
            return true;
    } else if (placeNow && (target.normal != Int3{} || isPlant(world.getBlock(target.block.x, target.block.y, target.block.z)))) {
        placeCooldown = input.secondaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        const bool aimedAtPlant = isPlant(world.getBlock(target.block.x, target.block.y, target.block.z));
        const Int3 cell =
            aimedAtPlant ? target.block
                         : Int3{ target.block.x + target.normal.x, target.block.y + target.normal.y, target.block.z + target.normal.z };
        const BlockId current = world.getBlock(cell.x, cell.y, cell.z);
        const BlockId placed = hud.hotbar[hud.selected];
        if (isPlant(placed) && !canSupportPlant(world.getBlock(cell.x, cell.y - 1, cell.z)))
            return false;
        if ((isOpenCell(current) || isWater(current)) && !player.occupies(cell) && world.setBlock(cell.x, cell.y, cell.z, placed))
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

Engine::Voxel::PlayerState App::playerState() const
{
    const Pose& pose = player.pose();
    Engine::Voxel::PlayerState state;
    state.x = pose.position.x;
    state.y = pose.position.y;
    state.z = pose.position.z;
    state.yaw = std::remainder(pose.yaw, 2.0f * std::numbers::pi_v<float>);
    state.pitch = pose.pitch;
    state.flying = player.flying();
    state.selectedSlot = static_cast<std::uint8_t>(hud.selected);
    state.hotbar.assign(hud.hotbar.begin(), hud.hotbar.end());
    state.timeOfDayHours = timeOfDayHours;
    return state;
}

bool App::playerNeedsSave(const Engine::Voxel::PlayerState& now, bool finish) const
{
    if (!savedPlayer)
        return true;
    const Engine::Voxel::PlayerState& was = *savedPlayer;
    if (now.hotbar != was.hotbar || now.selectedSlot != was.selectedSlot || now.flying != was.flying)
        return true;
    const double moved = std::hypot(std::hypot(now.x - was.x, now.y - was.y), now.z - was.z);
    if (moved > kSavePlayerDistance)
        return true;
    return finish && (moved > 0.01 || now.yaw != was.yaw || now.pitch != was.pitch || now.timeOfDayHours != was.timeOfDayHours);
}

void App::saveEdits(bool finish)
{
    using Clock = std::chrono::steady_clock;
    if (!finish && Clock::now() - lastSaveAttempt < kAutosaveInterval)
        return;

    const Engine::Voxel::PlayerState now = playerState();
    if (world.unsavedColumns() > 0 || playerNeedsSave(now, finish)) {
        lastSaveAttempt = Clock::now();
        world.saveModifiedColumns(finish ? std::numeric_limits<std::size_t>::max() : kColumnsPerAutosave);
        storage.writeLevel(levelFor(now));
        savedPlayer = now;
    }
    if (finish) {
        if (!storage.flush())
            std::fprintf(stderr, "Could not save the world: %s\n", storage.lastError().c_str());
        if (storage.damagedColumns() > 0)
            std::fprintf(stderr, "%zu saved chunk columns could not be read and were regenerated.\n", storage.damagedColumns());
    }
    hud.saveFailed = !storage.lastError().empty();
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
    const std::function<bool(Engine::Voxel::Int3)> playerIsThere = [this](Engine::Voxel::Int3 cell) { return player.occupies(cell); };

    float accumulator = 0.0f;
    const Clock::time_point start = Clock::now();
    Clock::time_point previousFrame = start;

    while (!window.shouldClose()) {
        window.pollEvents();

        const Clock::time_point now = Clock::now();
        const float frameSeconds = std::max(std::chrono::duration<float>(now - previousFrame).count(), 0.0f);
        previousFrame = now;
        frameStats.add(frameSeconds);

        input.update();
        handleToggleKeys();
        advanceTime(std::min(frameSeconds, kMaxFrameSeconds));
        for (std::size_t slot = 0; slot < Engine::Render::kHotbarSlots; ++slot)
            if (input.keyDown(GLFW_KEY_1 + static_cast<int>(slot)))
                hud.selected = slot;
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

        const float lookScale = std::clamp(fovScale, kZoomFactor, 1.0f);
        player.look(input.mouseDx() * static_cast<double>(lookScale), input.mouseDy() * static_cast<double>(lookScale));

        const bool hasGround = playerHasGround();
        hud.loading = !hasGround;
        accumulator = std::min(accumulator + std::min(frameSeconds, kMaxFrameSeconds), kTickSeconds * kMaxTicksPerFrame);
        const MoveInput move = readMoveInput();
        while (accumulator >= kTickSeconds) {
            if (hasGround)
                player.tick(move, around);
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
        const glm::dvec3 feet = player.feetAt(accumulator / kTickSeconds);
        updateAvatar(pose, feet, std::min(frameSeconds, kMaxFrameSeconds));
        updateWeather(pose, std::min(frameSeconds, kMaxFrameSeconds));
        const bool zooming = input.mouseCaptured() && input.keyDown(GLFW_KEY_C);
        const float fovTarget = (player.sprinting() ? kSprintFovFactor : 1.0f) * (zooming ? kZoomFactor : 1.0f);
        fovScale += (fovTarget - fovScale) * std::min(1.0f, kFovResponse * frameSeconds);

        std::optional<Engine::Voxel::RayHit> target;
        if (!inventoryOpen && hasGround) {
            target = findTarget(pose);
            if (target) {
                if (input.middleClicked())
                    pickBlock(*target);
                if (editBlocks(*target, frameSeconds))
                    target = findTarget(pose);
            }
        }
        if (!target && input.mouseCaptured() && !inventoryOpen && (input.primaryClicked() || input.secondaryClicked()))
            avatarAnimator.swing();
        const FrameView view{ .eye = pose, .camera = cameraPose(pose), .feet = feet };
        renderer->drawFrame(buildScene(view, std::chrono::duration<float>(now - start).count(), target));

        saveEdits();
    }
    saveEdits(true);
}

Engine::Render::RenderScene App::buildScene(const FrameView& view,
                                            float timeSeconds,
                                            const std::optional<Engine::Voxel::RayHit>& target) const
{
    const Pose& pose = view.camera;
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
    Engine::Render::SkyState sky = Engine::Render::skyAtHour(timeOfDayHours);
    const Engine::Render::WeatherState& state = weather.state();
    Engine::Render::applyHaze(sky, airTemperature, airHumidity);
    Engine::Render::applyWeather(sky, state.overcast, state.precipitation());
    scene.weather = state;
    scene.sun = sky.light;
    scene.atmosphere = sky.atmosphere;
    scene.atmosphere.cameraSky = cameraSky;
    {
        const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
        const double eyeLevel = pose.position.y - 1.0 / 9.0;
        const int eyeBlock = int(std::floor(eyeLevel));
        const double surface = double(eyeBlock) + Engine::Voxel::waterHeight(blockAt, int(std::floor(pose.position.x)), eyeBlock,
                                                                             int(std::floor(pose.position.z)));
        scene.atmosphere.underwater = surface > eyeLevel ? 1.0f : 0.0f;
    }
    scene.exposure = kExposure * (1.0f + 0.25f * state.overcast);
    scene.timeSeconds = timeSeconds;
    scene.debugView = debugView;
    scene.caveCulling = caveCulling;
    scene.hud = hud;
    if (target)
        scene.targetBlock = target->block;
    {
        const Engine::Render::AvatarBuild avatar =
            Engine::Render::buildAvatar(avatarAnimator.pose(), glm::vec3(view.feet - origin), avatarSky, avatarBlock);
        scene.avatar = Engine::Render::AvatarDraw{ .parts = avatar.parts, .inScene = cameraMode != CameraMode::FirstPerson };
    }

    if (showOverlay) {
        const MoveInput keys = readMoveInput();
        scene.overlay = Engine::Render::OverlayRequest{
            .frames = frameStats,
            .player = { .position = view.eye.position,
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
                        .cameraName = cameraMode == CameraMode::FirstPerson
                                          ? "FIRST PERSON"
                                          : (cameraMode == CameraMode::ThirdPersonBack ? "THIRD BACK" : "THIRD FRONT"),
                        .timeOfDayHours = timeOfDayHours,
                        .weatherMode = weather.mode(),
                        .weather = weather.state() },
        };
    }
    return scene;
}
}

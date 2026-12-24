#include "App.hpp"

#include "engine/core/Log.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/Atmosphere.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/render/Hud.hpp"
#include "engine/voxel/Biomes.hpp"
#include "engine/voxel/BlockPlacement.hpp"
#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/Fluids.hpp"
#include "engine/voxel/LegacyWorldImport.hpp"
#include "engine/voxel/WorldGenerator.hpp"
#include "engine/voxel/WorldSave.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <ctime>
#include <exception>
#include <filesystem>
#include <functional>
#include <numbers>
#include <span>
#include <stdexcept>

namespace Game {
namespace {
constexpr float kTickSeconds = Player::kTickSeconds;
constexpr int kMaxTicksPerFrame = 5;
constexpr float kMaxFrameSeconds = 0.25f;
constexpr float kSprintFovFactor = 1.10f;
constexpr float kFovResponse = 10.0f;
constexpr float kZoomFactor = 0.22f;
constexpr float kHeldSway = 0.10f;
constexpr float kHintSeconds = 12.0f;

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
constexpr std::size_t kColumnsPerFrameSaved = 1;

namespace Blocks = Engine::Voxel::Blocks;
constexpr std::array<Engine::Voxel::BlockId, Engine::Render::kHotbarSlots> kHotbar{
    Blocks::OakPlanks, Blocks::Cobblestone, Blocks::StoneBricks, Blocks::Glass,     Blocks::FirstStairs,
    Blocks::FirstSlab, Blocks::OakDoor,     Blocks::Torch,       Blocks::Glowstone,
};
}

Engine::GraphicsSettings App::readSettings()
{
    const Engine::SettingsParseResult result = Engine::loadSettingsFile(kSettingsFile);
    for (const std::string& warning : result.warnings)
        Engine::logWarning("{}", warning);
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
        Engine::logWarning("The level file in {} could not be read; the world continues with default settings.",
                           storage.directory().string());

    if (level && (level->generatorVersion != Engine::Voxel::kGeneratorVersion || level->seed != Engine::Voxel::kDefaultWorldSeed)) {
        const fs::path moved = unusedName(storage.directory().string() + ".outdated");
        fs::rename(storage.directory(), moved);
        Engine::logWarning("{} was made for different terrain; it is kept as {} and a new world is started.", storage.directory().string(),
                           moved.string());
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
        Engine::logWarning("{} was converted: {} changed chunk columns now live in {}. The original is kept as {}.", legacy.string(),
                           columns, storage.directory().string(), kept.string());
        return saved->player;
    } catch (const Engine::Voxel::OutdatedWorldSave&) {
        const fs::path kept = unusedName(legacy.string() + ".old");
        fs::rename(legacy, kept);
        Engine::logWarning("{} was made for older terrain; it is kept as {} and a new world is started.", legacy.string(), kept.string());
    } catch (const std::exception& problem) {
        const fs::path kept = unusedName(legacy.string() + ".damaged");
        fs::rename(legacy, kept);
        Engine::logWarning("{}; it is kept as {} and a new world is started.", problem.what(), kept.string());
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
    player.unstick(Player::BoxQuery([this](int x, int y, int z) { return world.blockBoxes(x, y, z, Engine::Voxel::BoxKind::Collision); }));

    Engine::logInfo("World ready: {} chunks, {} blocks, {} trees, {} crypt blocks at Y={}, {} mesh workers", stats.chunks, stats.blocks,
                    stats.overworld.treesCreated, stats.cryptBlocksPlaced, stats.cryptFloorY, world.workerCount());
}

App::~App()
{
    try {
        saveEdits(true);
    } catch (const std::exception& problem) {
        Engine::logWarning("Could not save the world on exit: {}", problem.what());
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
    weather.update(frameSeconds, airTemperature, airHumidity, { pose.position.x, pose.position.y, pose.position.z });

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
    if (muteKey(input.keyDown(GLFW_KEY_M)))
        audio.toggleMuted();
    if (cameraKey(input.keyDown(GLFW_KEY_F5)))
        cameraMode = static_cast<CameraMode>((static_cast<int>(cameraMode) + 1) % 3);
}

Pose App::cameraPose(const Pose& eye) const
{
    if (cameraMode == CameraMode::FirstPerson) {
        const glm::vec2 offset = strideOffset();
        Pose view = eye;
        view.position += glm::dvec3(eye.right() * offset.x + glm::vec3(0.0f, offset.y, 0.0f));
        return view;
    }
    const bool front = cameraMode == CameraMode::ThirdPersonFront;
    Pose view = eye;
    if (front) {
        view.yaw = eye.yaw + std::numbers::pi_v<float>;
        view.pitch = -eye.pitch;
    }
    const glm::dvec3 away = glm::dvec3(front ? eye.forward() : -eye.forward());
    const glm::dvec3 wanted = glm::normalize(away + glm::dvec3(0.0, kThirdPersonLift / kThirdPersonDistance, 0.0));
    const auto blocked = [](Engine::Voxel::BlockView& blocks, const glm::dvec3& at) {
        for (int corner = 0; corner < 8; ++corner) {
            const glm::dvec3 probe =
                at + glm::dvec3(corner & 1 ? kCameraClearance : -kCameraClearance, corner & 2 ? kCameraClearance : -kCameraClearance,
                                corner & 4 ? kCameraClearance : -kCameraClearance);
            const Engine::Voxel::BlockId id = blocks.get(static_cast<int>(std::floor(probe.x)), static_cast<int>(std::floor(probe.y)),
                                                         static_cast<int>(std::floor(probe.z)));
            if (Engine::Voxel::blockDefinition(id).solid)
                return true;
        }
        return false;
    };
    const double distance = world.read([&](Engine::Voxel::BlockView& blocks) {
        double clear = 0.0;
        while (clear + kCameraStep <= kThirdPersonDistance && !blocked(blocks, eye.position + wanted * (clear + kCameraStep)))
            clear += kCameraStep;
        return clear;
    });
    view.position = eye.position + wanted * std::max(distance - kCameraMargin, 0.0);
    return view;
}

void App::updateAvatar(const Pose& eye, const glm::dvec3& feet, float frameSeconds)
{
    const BlockLight here = lightAt(feet + glm::dvec3(0.0, 1.0, 0.0));
    const float follow = 1.0f - std::exp(-frameSeconds / 0.12f);
    avatarLight.sky += (here.sky - avatarLight.sky) * follow;
    avatarLight.block += (here.block - avatarLight.block) * follow;

    avatarAnimator.update(frameSeconds, { .velocity = player.velocityPerSecond(),
                                          .viewYaw = eye.yaw,
                                          .viewPitch = eye.pitch,
                                          .grounded = player.grounded(),
                                          .sneaking = player.sneaking(),
                                          .flying = player.flying(),
                                          .swimming = player.inWater(),
                                          .swimSprinting = player.swimSprinting() });
}

BlockLight App::lightAt(const glm::dvec3& position) const
{
    using namespace Engine::Voxel;
    const glm::ivec3 cell(glm::floor(position));
    const std::uint8_t light = world.getLight(cell.x, cell.y, cell.z);
    if (light == kUnknownLight)
        return {};
    return { float(skyLightOf(light)) / float(MaxLight), float(blockLightOf(light)) / float(MaxLight) };
}

void App::updateStride(float frameSeconds)
{
    stride.update(frameSeconds, { .horizontalSpeed = player.horizontalSpeed(),
                                  .verticalSpeed = player.verticalSpeed(),
                                  .grounded = player.grounded(),
                                  .flying = player.flying(),
                                  .inWater = player.inWater(),
                                  .climbing = player.climbing() });
}

glm::vec2 App::strideOffset() const
{
    return settings.viewBobbing * stride.viewOffset();
}

void App::updateSound(const FrameView& view, float frameSeconds)
{
    Soundscape* scene = audio.scene();
    if (!scene)
        return;
    const Hearing hearing{ .ears = view.camera, .feet = view.feet, .submerged = submerged, .sneaking = player.sneaking() };
    scene->moved(stride.events(), hearing, weather.state(), world);
    scene->update(frameSeconds, hearing, weather.state(), world);
}

bool App::eyesUnderwater(const glm::dvec3& eyes) const
{
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    const double eyeLevel = eyes.y - 1.0 / 9.0;
    const int eyeBlock = static_cast<int>(std::floor(eyeLevel));
    const double depth =
        Engine::Voxel::waterHeight(blockAt, static_cast<int>(std::floor(eyes.x)), eyeBlock, static_cast<int>(std::floor(eyes.z)));
    return static_cast<double>(eyeBlock) + depth > eyeLevel;
}

void App::updateDebris(float frameSeconds)
{
    if (debris.count() == 0)
        return;
    world.read([&](Engine::Voxel::BlockView& blocks) {
        debris.update(frameSeconds, [&blocks](int x, int y, int z) { return Engine::Voxel::blockDefinition(blocks.get(x, y, z)).solid; });
    });
}

std::optional<Engine::Voxel::RayHit> App::findTarget(const Pose& pose) const
{
    const glm::dvec3 direction{ pose.forward() };
    return world.read([&](Engine::Voxel::BlockView& blocks) {
        return Engine::Voxel::raycastBoxes(
            { pose.position.x, pose.position.y, pose.position.z }, { direction.x, direction.y, direction.z }, kReach,
            [&blocks](int x, int y, int z) { return blocks.boxes(x, y, z, Engine::Voxel::BoxKind::Selection); });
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
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    const Int3 front{ target.block.x + target.normal.x, target.block.y + target.normal.y, target.block.z + target.normal.z };
    const BlockLight light = lightAt(glm::dvec3(front.x, front.y, front.z) + 0.5);
    if (breakNow) {
        breakCooldown = input.primaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
        const PlacedBlock emptied{ target.block, Air };
        return target.block.y > WorldMinY && applyEdit({ &emptied, 1 }, light);
    }
    if (!placeNow)
        return false;
    if (isInteractive(blockAt(target.block.x, target.block.y, target.block.z)) && !player.sneaking()) {
        if (!input.secondaryClicked())
            return false;
        const std::vector<PlacedBlock> changes = toggleInteractive(target.block, blockAt);
        EditHistory::Changes moved;
        if (changes.empty() || !world.setBlocks(changes, ChunkManager::LightUpdate::Now, &moved))
            return false;
        showChanges(moved, light);
        return true;
    }
    const PlacementRequest request{ hud.hotbar[hud.selected], target.block, target.normal, target.point, player.pose().yaw };
    const std::optional<PlacementResult> plan = planPlacement(request, blockAt);
    if (!plan)
        return false;
    placeCooldown = input.secondaryClicked() ? kRepeatDelaySeconds : kRepeatIntervalSeconds;
    return std::ranges::all_of(*plan, [this](const PlacedBlock& block) { return leavesPlayerFree(block); }) &&
           applyEdit({ plan->blocks.data(), static_cast<std::size_t>(plan->count) }, light);
}

bool App::leavesPlayerFree(const Engine::Voxel::PlacedBlock& block) const
{
    return !player.intersects(block.cell, Engine::Voxel::shapeBoxes(block.id, Engine::Voxel::BoxKind::Collision));
}

bool App::applyEdit(std::span<const Engine::Voxel::PlacedBlock> blocks, BlockLight light)
{
    using namespace Engine::Voxel;
    EditHistory::Changes changes;
    if (!world.setBlocks(blocks, ChunkManager::LightUpdate::Now, &changes))
        return false;
    showChanges(changes, light);
    history.record(std::move(changes));
    return true;
}

void App::showChanges(std::span<const Engine::Voxel::BlockChange> changes, BlockLight light)
{
    using namespace Engine::Voxel;
    for (const BlockChange& change : changes)
        if (change.after == Air)
            debris.burst(change.cell, change.before, shapeBoxes(change.before, BoxKind::Visual), light);
    if (Soundscape* scene = audio.scene())
        scene->blocksChanged(changes);
}

void App::stepThroughHistory()
{
    const bool control = input.mouseCaptured() && (input.keyDown(GLFW_KEY_LEFT_CONTROL) || input.keyDown(GLFW_KEY_RIGHT_CONTROL));
    const bool undo = undoKey(control && input.keyDown(GLFW_KEY_Z));
    const bool redo = redoKey(control && input.keyDown(GLFW_KEY_Y));
    const EditHistory::CellCheck mayPlace = [this](const Engine::Voxel::PlacedBlock& block) { return leavesPlayerFree(block); };
    if (undo)
        showChanges(history.undo(world, mayPlace), avatarLight);
    else if (redo)
        showChanges(history.redo(world, mayPlace), avatarLight);
}

void App::pickBlock(const Engine::Voxel::RayHit& target)
{
    const Engine::Voxel::BlockId id = Engine::Voxel::itemOf(world.getBlock(target.block.x, target.block.y, target.block.z));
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
    } else if (const auto tab = Engine::Render::inventoryTabAt(x, y, extent.width, extent.height)) {
        hud.inventoryTab = *tab;
    } else if (const auto block = Engine::Render::inventorySlotAt(x, y, extent.width, extent.height, hud.inventoryTab)) {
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
    const glm::dvec3 eyes = player.standingEyes();
    state.x = eyes.x;
    state.y = eyes.y;
    state.z = eyes.z;
    state.yaw = std::remainder(pose.yaw, 2.0f * std::numbers::pi_v<float>);
    state.pitch = pose.pitch;
    state.flying = player.flying();
    state.selectedSlot = static_cast<std::uint8_t>(hud.selected);
    state.hotbar.assign(hud.hotbar.begin(), hud.hotbar.end());
    state.timeOfDayHours = timeOfDayHours;
    return state;
}

bool App::playerNeedsSave(const Engine::Voxel::PlayerState& now) const
{
    if (!savedPlayer)
        return true;
    const Engine::Voxel::PlayerState& was = *savedPlayer;
    if (now.hotbar != was.hotbar || now.selectedSlot != was.selectedSlot || now.flying != was.flying)
        return true;
    return std::hypot(now.x - was.x, now.y - was.y, now.z - was.z) > kSavePlayerDistance;
}

void App::saveEdits(bool finish)
{
    using Clock = std::chrono::steady_clock;
    if (finish) {
        columnsToSave = 0;
        world.saveModifiedColumns();
        savePlayer(true);
        if (!storage.flush())
            Engine::logWarning("Could not save the world: {}", storage.lastError());
        if (storage.damagedColumns() > 0)
            Engine::logWarning("{} saved chunk columns could not be read and were regenerated.", storage.damagedColumns());
        return;
    }
    if (columnsToSave > 0) {
        const std::size_t batch = std::min(columnsToSave, kColumnsPerFrameSaved);
        columnsToSave = world.saveModifiedColumns(batch) == 0 ? 0 : columnsToSave - batch;
    }
    if (Clock::now() - lastSaveAttempt < kAutosaveInterval)
        return;
    lastSaveAttempt = Clock::now();
    columnsToSave = world.unsavedColumns();
    savePlayer(columnsToSave > 0);
    hud.saveFailed = !storage.lastError().empty();
}

void App::savePlayer(bool always)
{
    const Engine::Voxel::PlayerState now = playerState();
    if (!always && !playerNeedsSave(now))
        return;
    storage.writeLevel(levelFor(now));
    savedPlayer = now;
}

void App::run()
{
    using Clock = std::chrono::steady_clock;
    const auto blockAt = [this](int x, int y, int z) { return world.getBlock(x, y, z); };
    Player::Surroundings around;
    around.isSolid = [this](int x, int y, int z) { return world.isSolidBlock(x, y, z); };
    around.boxes = [this](int x, int y, int z) { return world.blockBoxes(x, y, z, Engine::Voxel::BoxKind::Collision); };
    around.climbable = [blockAt](int x, int y, int z) { return Engine::Voxel::isClimbable(blockAt(x, y, z)); };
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
        hud.showHint = !showOverlay && std::chrono::duration<float>(now - start).count() < kHintSeconds;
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
            if (Soundscape* scene = audio.scene(); scene && !gravity.landed().empty())
                scene->blocksLanded(gravity.landed());
            fluids.step(world);
            accumulator -= kTickSeconds;
        }

        vulkan.updateSwapchain();
        const Pose pose = player.poseAt(accumulator / kTickSeconds);
        const glm::dvec3 feet = player.feetAt(accumulator / kTickSeconds);
        const float step = std::min(frameSeconds, kMaxFrameSeconds);
        updateAvatar(pose, feet, step);
        updateStride(step);
        updateDebris(step);
        updateWeather(pose, step);
        heldItem.update(step, hud.hotbar[hud.selected]);
        const bool zooming = input.mouseCaptured() && input.keyDown(GLFW_KEY_C);
        const float fovTarget = (player.sprinting() ? kSprintFovFactor : 1.0f) * (zooming ? kZoomFactor : 1.0f);
        fovScale += (fovTarget - fovScale) * std::min(1.0f, kFovResponse * frameSeconds);

        std::optional<Engine::Voxel::RayHit> target;
        if (!inventoryOpen && hasGround) {
            stepThroughHistory();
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
        submerged = eyesUnderwater(view.camera.position);
        updateSound(view, step);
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
    Engine::Render::applyThunder(sky, state.thunder);
    Engine::Render::applyLightning(sky, state.flash * settings.lightningFlash);
    scene.weather = state;
    scene.sun = sky.light;
    scene.atmosphere = sky.atmosphere;
    scene.atmosphere.cameraSky = cameraSky;
    scene.atmosphere.underwater = submerged ? 1.0f : 0.0f;
    scene.exposure = kExposure * (1.0f + 0.10f * state.overcast);
    scene.timeSeconds = timeSeconds;
    scene.debugView = debugView;
    scene.caveCulling = caveCulling;
    scene.hud = hud;
    if (target)
        scene.target = Engine::Render::TargetBoxes{ target->block, world.blockBoxes(target->block.x, target->block.y, target->block.z,
                                                                                    Engine::Voxel::BoxKind::Selection) };
    {
        const Engine::Render::AvatarBuild avatar =
            Engine::Render::buildAvatar(avatarAnimator.pose(), glm::vec3(view.feet - origin), avatarLight.sky, avatarLight.block);
        scene.avatar = Engine::Render::AvatarDraw{ .parts = avatar.parts, .inScene = cameraMode != CameraMode::FirstPerson };
    }

    debris.append(scene.props, origin);
    const glm::vec2 sway = kHeldSway * strideOffset();
    const float swing = avatarAnimator.swingProgress();
    scene.heldLamp = heldItem.lamp(pose, origin, swing, sway);
    if (cameraMode == CameraMode::FirstPerson)
        heldItem.append(scene.props, pose, origin, swing, sway, avatarLight);
    else if (scene.heldLamp)
        scene.heldLamp->carriedScale = 0.0f;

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
                        .weather = weather.state(),
                        .strikeCount = weather.strikeCount(),
                        .soundState = !audio.available() ? "NONE" : (audio.isMuted() ? "OFF" : "ON") },
        };
    }
    return scene;
}
}

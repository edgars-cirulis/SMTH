#pragma once

#include "Debris.hpp"
#include "Dice.hpp"
#include "EditHistory.hpp"
#include "HeldItem.hpp"
#include "Player.hpp"
#include "Soundscape.hpp"
#include "Stride.hpp"
#include "chat/Chat.hpp"
#include "engine/core/Settings.hpp"
#include "engine/render/AvatarAnimator.hpp"
#include "engine/render/RenderScene.hpp"
#include "engine/render/Weather.hpp"
#include "engine/voxel/ChunkManager.hpp"
#include "engine/voxel/FluidSimulation.hpp"
#include "engine/voxel/GravityBlocks.hpp"
#include "engine/voxel/Raycast.hpp"
#include "engine/voxel/WorldStorage.hpp"
#include "items/Inventory.hpp"
#include "mobs/Creatures.hpp"
#include "survival/Containers.hpp"
#include "survival/Drops.hpp"
#include "survival/Goals.hpp"
#include "survival/Mining.hpp"
#include "survival/Vitals.hpp"
#include "world/SavedGame.hpp"

#include <chrono>
#include <deque>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace Game {
enum class CameraMode : std::uint8_t { FirstPerson, ThirdPersonBack, ThirdPersonFront };

struct Controls {
    MoveInput move;
    double lookX = 0.0;
    double lookY = 0.0;
    bool primaryClicked = false;
    bool primaryHeld = false;
    bool secondaryClicked = false;
    bool secondaryHeld = false;
    bool middleClicked = false;
    bool zoom = false;
    int scroll = 0;
    std::optional<std::size_t> slot;
    bool dropOne = false;
    bool dropAll = false;
    bool undo = false;
    bool redo = false;
};

struct Notice {
    std::string title;
    std::string text;
    ItemId icon = kNoItem;
    float age = 0.0f;
    bool goal = false;
};

enum class Station : std::uint8_t { None, Pack, Table, Furnace, Chest };

struct OpenStation {
    Station kind = Station::None;
    Engine::Voxel::Int3 cell{};
};

struct FrameView {
    Pose eye;
    Pose camera;
    glm::dvec3 feet{ 0.0 };
};

struct Comfort {
    float viewBobbing = 0.5f;
    float lightningFlash = 1.0f;
    float fieldOfView = 70.0f;
};

class Session {
   public:
    Session(Engine::Voxel::ChunkManager& world, const std::filesystem::path& folder, const Engine::GraphicsSettings& settings);
    ~Session();

    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    void update(float frameSeconds, const Controls& controls, Soundscape* sound);
    void updateIdle(float frameSeconds, Soundscape* sound);
    Engine::Render::RenderScene scene(float aspect, float timeSeconds, const Comfort& comfort);
    void save(bool finish);

    bool creative() const noexcept { return rules.mode == GameMode::Creative; }
    bool dead() const noexcept { return !creative() && vitals.dead(); }
    bool worldLost() const noexcept { return lost; }
    void respawn();
    void setMode(GameMode mode);
    void teleport(const glm::dvec3& feet);
    void hurtPlayer(float amount, Harm harm, const glm::dvec3& push = {});
    void give(const ItemStack& stack);
    void throwOut(ItemStack stack);
    void craft(const ItemStack& result);
    void notice(std::string title, std::string text, ItemId icon, bool goal);
    void feat(Feat feat, int subject = 0);
    void gainExperience(int amount);
    OpenStation takeStation();
    Chest& chestAt(Engine::Voxel::Int3 cell);
    Furnace& furnaceAt(Engine::Voxel::Int3 cell) { return containers.furnaceAt(cell); }
    bool stationInReach(const OpenStation& open) const;
    void collectSmelting(Furnace& furnace);
    void enterChat(std::string_view text);
    glm::dvec3 spawnPoint() const;
    float daylight() const noexcept;
    bool night() const noexcept { return daylight() < 0.35f; }
    Engine::Voxel::Biome biomeAt(int x, int z) const;
    std::optional<std::string> locate(std::string_view place) const;
    int surfaceAt(int x, int z) const;
    float breakingShare() const noexcept { return breaking; }
    float usingShare() const noexcept;
    float bowDraw() const noexcept { return drawing; }
    void applySettings(const Engine::GraphicsSettings& settings);

    WorldRules rules;
    Vitals vitals;
    Inventory inventory;
    Player player;
    Chat chat;
    Journal journal;
    Creatures creatures;
    Drops drops;
    Statistics statistics;
    Engine::Render::Weather weather;
    std::deque<Notice> notices;
    std::optional<glm::dvec3> home;
    CameraMode cameraMode = CameraMode::FirstPerson;
    float timeOfDayHours = 8.0f;
    int day = 1;
    float hurtFlash = 0.0f;
    float sleeping = 0.0f;
    float labelSeconds = 0.0f;
    std::uint32_t worldSeed = 0;
    bool wardenDefeated = false;
    bool saveFailed = false;
    bool loading = true;
    std::string deathReason;
    std::uint32_t aimedMob = 0;
    std::optional<Engine::Voxel::RayHit> target;
    Engine::Render::DebugView debugView = Engine::Render::DebugView::Off;
    bool caveCulling = true;

   private:
    void openWorld(const Engine::GraphicsSettings& settings);
    void tick(const Controls& controls);
    void tickBody();
    void tickCreatures();
    void tickContainers();
    void tickDiscoveries();
    void advanceTime(float seconds);
    void updateWeather(const glm::dvec3& eyes, float seconds);
    void updateSleep(float seconds);
    void handleSlots(const Controls& controls);
    void act(const Controls& controls, float seconds);
    void mine(const Controls& controls, float seconds);
    void breakBlock(Engine::Voxel::Int3 cell);
    void attack(Mob& mob);
    bool useMob(Mob& mob);
    bool useBlock(const Engine::Voxel::RayHit& hit);
    bool useItemOnBlock(const Engine::Voxel::RayHit& hit);
    void useHeld(const Controls& controls, float seconds);
    bool placeBlock(const Engine::Voxel::RayHit& hit, bool clicked);
    void finishUsing();
    void shootBow();
    void sleepIn(Engine::Voxel::Int3 cell);
    void pickBlock(const Engine::Voxel::RayHit& hit);
    void die();
    void stepThroughHistory(const Controls& controls);
    bool applyEdit(std::span<const Engine::Voxel::PlacedBlock> blocks, BlockLight light, bool collectLoot);
    void showChanges(std::span<const Engine::Voxel::BlockChange> changes, BlockLight light);
    void collectChanges(std::span<const Engine::Voxel::BlockChange> changes, ItemId tool);
    bool leavesRoom(const Engine::Voxel::PlacedBlock& block) const;
    std::optional<Engine::Voxel::RayHit> findTarget(const Pose& pose) const;
    BlockLight lightAt(const glm::dvec3& position) const;
    bool playerHasGround() const;
    bool eyesUnderwater(const glm::dvec3& eyes) const;
    Pose cameraPose(const Pose& eye, const Comfort& comfort) const;
    void updateAvatar(const Pose& eye, const glm::dvec3& feet, float seconds);
    Habitat habitat() const;
    Quarry quarry() const;
    Engine::Voxel::PlayerState playerState() const;
    SavedGame savedGame() const;
    void writeLevel();
    ItemId heldId() const noexcept { return inventory.hand().empty() ? kNoItem : inventory.hand().id; }
    void useOneHeld();
    Player::Surroundings surroundings() const;

    Engine::Voxel::ChunkManager& world;
    Engine::Voxel::WorldStorage storage;
    Engine::Voxel::StarterWorldStats start;
    Player::Surroundings around;
    Engine::Voxel::GravityBlocks gravity;
    Engine::Voxel::FluidSimulation fluids;
    Containers containers;
    Dice dice;
    Soundscape* sound = nullptr;

    Engine::Render::AvatarAnimator avatar;
    BlockLight avatarLight;
    HeldItem heldItem;
    Debris debris;
    EditHistory history;
    Stride stride;
    OpenStation station;

    float accumulator = 0.0f;
    float fovScale = 1.0f;
    float breaking = 0.0f;
    float chipClock = 0.0f;
    float breakCooldown = 0.0f;
    float placeCooldown = 0.0f;
    float attackCooldown = 0.0f;
    float usingSeconds = -1.0f;
    float drawing = 0.0f;
    float shake = 0.0f;
    std::optional<Engine::Voxel::Int3> breakingCell;
    ItemId usingItem = kNoItem;
    ItemId labelled = kNoItem;
    bool lost = false;
    bool deathHandled = false;

    float airTemperature = 0.1f;
    float airHumidity = 0.0f;
    float cameraSky = 1.0f;
    bool submerged = false;
    float climateAge = 1.0e9f;
    float sampledTemperature = 0.1f;
    float sampledHumidity = 0.0f;
    float discoveryClock = 0.0f;

    std::chrono::steady_clock::time_point lastSave;
    std::size_t columnsToSave = 0;
};

std::string harmMessage(Harm harm);
void appendArmor(std::vector<Engine::Render::AvatarInstance>& out, const Engine::Render::AvatarBuild& body, const Inventory& inventory);
}

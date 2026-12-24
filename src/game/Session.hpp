#pragma once

#include "Debris.hpp"
#include "Dice.hpp"
#include "EditHistory.hpp"
#include "HeldItem.hpp"
#include "Player.hpp"
#include "Soundscape.hpp"
#include "Stride.hpp"
#include "chat/Chat.hpp"
#include "combat/Fighter.hpp"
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
#include "items/Recipes.hpp"
#include "mobs/Creatures.hpp"
#include "progress/Chronicle.hpp"
#include "progress/Skills.hpp"
#include "survival/Containers.hpp"
#include "survival/Drops.hpp"
#include "survival/Goals.hpp"
#include "survival/Mining.hpp"
#include "survival/Vitals.hpp"
#include "world/Regions.hpp"
#include "world/Rift.hpp"
#include "world/SavedGame.hpp"

#include <array>
#include <chrono>
#include <deque>
#include <filesystem>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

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
    bool dodge = false;
};

struct Notice {
    std::string title;
    std::string text;
    ItemId icon = kNoItem;
    float age = 0.0f;
    bool goal = false;
};

struct Popup {
    enum class Kind : std::uint8_t { Damage, Strong, Guard, Harm };
    glm::dvec3 place{ 0.0 };
    std::string text;
    Kind kind = Kind::Damage;
    float age = 0.0f;
    float drift = 0.0f;
};

struct Banner {
    std::string title;
    std::string text;
    float age = 0.0f;
    std::uint32_t color = 0xf3b53f;
};

struct Landmark {
    enum class Kind : std::uint8_t { Home, Stone, Glimmer, Village, Crypt, Rift };
    Kind kind = Kind::Home;
    glm::dvec3 place{ 0.0 };
    std::string name;
};

struct Practice {
    float gained = 0.0f;
    float age = 1.0e6f;
};

enum class BookPage : std::uint8_t { None, Skills, Goals, Story, Travel };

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
    ItemStack finished(const ItemStack& plain) const;
    void craft(const Recipe& recipe, const ItemStack& made);
    void notice(std::string title, std::string text, ItemId icon, bool goal);
    void feat(Feat feat, int subject = 0);
    void gainExperience(int amount);
    OpenStation takeStation();
    BookPage takePage();
    void practise(Skill skill, float amount);
    void choosePerk(Boon boon);
    void announce(std::string title, std::string text, std::uint32_t color);
    void popup(const glm::dvec3& place, std::string text, Popup::Kind kind);
    bool mayTravel() const;
    bool travel(std::size_t stone);
    bool openRift(bool nearby);
    std::optional<glm::vec2> onScreen(const glm::dvec3& place) const;
    float guardShare() const noexcept { return guardAmount; }
    std::string promptFor() const;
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
    Skills skills;
    Fighter fighter;
    Chronicle chronicle;
    Rift rift;
    Region land;
    std::vector<Popup> popups;
    std::vector<Landmark> landmarks;
    std::array<Practice, kSkills> practice{};
    std::optional<Banner> banner;
    std::uint32_t foe = 0;
    float foeSeconds = 0.0f;
    float hitMark = 0.0f;
    bool hitStrong = false;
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
    void fight(const Controls& controls, float seconds, double wall);
    void deliver(const Blow& blow, double wall);
    void wound(Mob& mob, const Blow& blow, float riposte);
    void castBolt();
    void dodge(const MoveInput& move);
    void guardAgainst(const CreatureEvents::Strike& strike);
    void swingAs(SwingStyle style, float seconds = Engine::Render::AvatarAnimator::kSwingSeconds);
    void showDamage(const glm::dvec3& place, float damage, bool strong);
    void watch(const Mob& mob);
    void tickFeel(float seconds);
    void tickRift();
    void spawnWave();
    void closeRift();
    void tickRegions();
    void refreshLandmarks();
    void touchWaystone(Engine::Voxel::Int3 cell);
    std::optional<Engine::Voxel::Int3> waystoneAt(Engine::Voxel::Int3 cell) const;
    void harvested(Engine::Voxel::Int3 cell);
    void mined(Engine::Voxel::Int3 cell, Engine::Voxel::BlockId id, ItemId tool, float needed);
    std::vector<Engine::Voxel::PlacedBlock> connected(Engine::Voxel::Int3 from,
                                                      Engine::Voxel::BlockId id,
                                                      std::size_t most,
                                                      bool upwards) const;
    std::optional<glm::dvec3> standingNear(const glm::dvec3& middle, double least, double most, int height);
    float cropSeconds(float low, float high);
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
    double reach() const noexcept { return creative() ? 6.0 : 4.6; }
    Player::Surroundings surroundings() const;
    bool shielded() const noexcept
    {
        return inventory.offhand.id != kNoItem && itemDefinition(inventory.offhand.id).tool == ToolKind::Shield;
    }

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
    BookPage page = BookPage::None;

    float accumulator = 0.0f;
    float fovScale = 1.0f;
    float breaking = 0.0f;
    float chipClock = 0.0f;
    float breakCooldown = 0.0f;
    float placeCooldown = 0.0f;
    float usingSeconds = -1.0f;
    float drawing = 0.0f;
    float shake = 0.0f;
    float guardAmount = 0.0f;
    float sprintAmount = 0.0f;
    float landingDip = 0.0f;
    float craftRoll = 1.0f;
    float regionSeconds = 0.0f;
    float riftHum = 0.0f;
    float strayed = 0.0f;
    glm::vec2 handLag{ 0.0f };
    SwingStyle swingStyle = SwingStyle::Chop;
    bool threatened = false;
    bool rightBusy = false;
    bool striking = false;
    std::uint32_t strikesSeen = 0;
    Region candidate;
    glm::mat4 lastView{ 1.0f };
    glm::dvec3 lastOrigin{ 0.0 };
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

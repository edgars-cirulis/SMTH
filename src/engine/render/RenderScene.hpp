#pragma once

#include "FrameStats.hpp"
#include "Lamps.hpp"
#include "ShaderInterface.hpp"
#include "Weather.hpp"
#include "engine/voxel/BlockShape.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>
#include <vector>

namespace Engine::Render {
struct CameraView {
    glm::mat4 view{ 1.0f };
    glm::mat4 proj{ 1.0f };
    glm::vec3 position{ 0.0f };
    glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    glm::vec3 up{ 0.0f, 1.0f, 0.0f };
    float fovRadians = 1.0f;
    float aspect = 1.0f;
    float nearPlane = 0.1f;
    float farPlane = 2000.0f;
};

struct Sun {
    glm::vec3 direction{ 0.0f, 1.0f, 0.0f };
    float intensity = 1.0f;
    glm::vec3 color{ 1.0f };
};

struct Atmosphere {
    glm::vec3 zenith{ 0.0f };
    glm::vec3 horizon{ 0.0f };
    glm::vec3 fog{ 0.0f };
    glm::vec3 ambientSky{ 0.0f };
    glm::vec3 ambientGround{ 0.0f };
    glm::vec3 sunDirection{ 0.0f, 1.0f, 0.0f };
    glm::vec3 moonDirection{ 0.0f, -1.0f, 0.0f };
    float dayAmount = 1.0f;
    float twilight = 0.0f;
    float starVisibility = 0.0f;
    float underwater = 0.0f;
    float fogScale = 1.0f;
    glm::vec3 airLight{ 0.0f };
    glm::vec3 airDirection{ 0.0f, 1.0f, 0.0f };
    float hazeDensity = 0.0f;
    float hazeHeight = 48.0f;
    float cameraSky = 1.0f;
};

enum class DebugView : std::uint32_t { Off, Cascades, Shadow };

struct PlayerDiagnostics {
    glm::dvec3 position{ 0.0 };
    float horizontalSpeed = 0.0f;
    float verticalSpeed = 0.0f;
    bool grounded = false;
    bool inputFocused = false;
    bool mouseCaptured = false;
    bool keyForward = false;
    bool keyLeft = false;
    bool keyBack = false;
    bool keyRight = false;
    bool keyJump = false;
    bool keySneak = false;
    bool keySprint = false;
    bool flying = false;
    bool sneaking = false;
    bool sprinting = false;
    const char* cameraName = "FIRST PERSON";
    float timeOfDayHours = 12.0f;
    WeatherMode weatherMode = WeatherMode::Auto;
    WeatherState weather;
    std::uint32_t strikeCount = 0;
    const char* soundState = "ON";
};

inline constexpr std::size_t kHotbarSlots = 9;

struct HudState {
    std::array<Voxel::BlockId, kHotbarSlots> hotbar{};
    std::size_t selected = 0;
    bool saveFailed = false;
    bool loading = false;
    bool showHint = false;
    bool inventoryOpen = false;
    std::size_t inventoryTab = 0;
    float cursorX = 0.0f;
    float cursorY = 0.0f;
};

struct OverlayRequest {
    FrameStats frames;
    PlayerDiagnostics player;
};

struct AvatarDraw {
    std::array<AvatarInstance, kAvatarPartCount> parts{};
    bool inScene = true;
};

struct TargetBoxes {
    Voxel::Int3 block{};
    Voxel::BoxList boxes;
};

struct RenderScene {
    CameraView camera;
    Sun sun;
    Atmosphere atmosphere;
    WeatherState weather;
    float exposure = 1.0f;
    float timeSeconds = 0.0f;
    DebugView debugView = DebugView::Off;
    bool caveCulling = true;
    Voxel::Int3 originChunk{};
    std::optional<TargetBoxes> target;
    std::optional<AvatarDraw> avatar;
    std::vector<AvatarInstance> props;
    std::optional<Lamp> heldLamp;
    HudState hud;
    std::optional<OverlayRequest> overlay;
};
}

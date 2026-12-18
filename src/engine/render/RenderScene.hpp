#pragma once

#include "FrameStats.hpp"
#include "engine/voxel/VoxelTypes.hpp"

#include <array>
#include <cstddef>
#include <cstdint>
#include <glm/glm.hpp>
#include <optional>

namespace Engine::Render {

// Positions are relative to the render origin, see RenderScene::originChunk.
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
    // Unit vector from a surface towards the light.
    glm::vec3 direction{ 0.0f, 1.0f, 0.0f };
    float intensity = 1.0f;
    glm::vec3 color{ 1.0f };
};

// What the sky, fog and ambient light look like at one time of day. Colours
// are linear HDR, applied before exposure and tone mapping.
struct Atmosphere {
    glm::vec3 zenith{ 0.0f };
    glm::vec3 horizon{ 0.0f };
    glm::vec3 fog{ 0.0f };
    glm::vec3 ambientSky{ 0.0f };                // Irradiance from above.
    glm::vec3 ambientGround{ 0.0f };             // Irradiance bouncing up from below.
    glm::vec3 sunDirection{ 0.0f, 1.0f, 0.0f };  // The real sun; may be below the horizon.
    glm::vec3 moonDirection{ 0.0f, -1.0f, 0.0f };
    float dayAmount = 1.0f;       // 0 at night, 1 in daylight.
    float twilight = 0.0f;        // 1 around sunrise and sunset.
    float starVisibility = 0.0f;  // 0 by day, 1 at night.
    float underwater = 0.0f;      // 1 while the camera is inside water.
};

enum class DebugView : std::uint32_t { Off, Cascades, Shadow };

// Game state shown by the diagnostics overlay.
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
    float timeOfDayHours = 12.0f;
};

inline constexpr std::size_t kHotbarSlots = 9;

// Shown whether or not the diagnostics overlay is.
struct HudState {
    std::array<Voxel::BlockId, kHotbarSlots> hotbar{};
    std::size_t selected = 0;  // Index into the hotbar.
    bool saveFailed = false;
    bool loading = false;  // The player waits for the terrain under them.
    // The creative inventory covers the screen. The cursor is in window pixels from the top-left corner.
    bool inventoryOpen = false;
    float cursorX = 0.0f;
    float cursorY = 0.0f;
};

struct OverlayRequest {
    FrameStats frames;
    PlayerDiagnostics player;
};

struct RenderScene {
    CameraView camera;
    Sun sun;  // The light that casts shadows, see skyAtHour().
    Atmosphere atmosphere;
    float exposure = 1.0f;
    float timeSeconds = 0.0f;
    DebugView debugView = DebugView::Off;
    // Chunk column the world is rendered relative to, which keeps float
    // precision at large coordinates. y is always zero.
    Voxel::Int3 originChunk{};
    std::optional<Voxel::Int3> targetBlock;  // Outlined; world block position.
    HudState hud;
    std::optional<OverlayRequest> overlay;  // Empty hides the diagnostics.
};

}  // namespace Engine::Render

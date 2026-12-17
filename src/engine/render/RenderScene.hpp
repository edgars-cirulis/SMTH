#pragma once

#include "FrameStats.hpp"
#include "engine/voxel/VoxelTypes.hpp"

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
    bool keySprint = false;
};

struct OverlayRequest {
    FrameStats frames;
    PlayerDiagnostics player;
};

struct RenderScene {
    CameraView camera;
    Sun sun;
    float exposure = 1.0f;
    float timeSeconds = 0.0f;
    DebugView debugView = DebugView::Off;
    // Chunk column the world is rendered relative to, which keeps float
    // precision at large coordinates. y is always zero.
    Voxel::Int3 originChunk{};
    std::optional<OverlayRequest> overlay;  // Empty hides the overlay.
};

}  // namespace Engine::Render

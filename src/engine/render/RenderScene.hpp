#pragma once
#include <array>
#include <cstdint>
#include <glm/glm.hpp>
#include <vector>

struct RenderCameraData {
    glm::mat4 view{ 1.0f };
    glm::mat4 proj{ 1.0f };
    glm::vec3 position{ 0.0f };
    float _pad0 = 0.0f;

    glm::vec3 forward{ 0.0f, 0.0f, -1.0f };
    float fovRadians = 1.0f;
    float nearPlane = 0.1f;
    glm::vec3 right{ 1.0f, 0.0f, 0.0f };
    float aspect = 1.0f;
    float farPlane = 2000.0f;
    glm::vec3 up{ 0.0f, 1.0f, 0.0f };
    float _pad1 = 0.0f;
};

struct DrawItem {
    uint32_t meshId = 0;
    uint32_t materialId = 0;
    uint32_t transformIndex = 0;
    uint32_t _pad0 = 0;
};

struct DirectionalLight {
    // Unit vector pointing FROM the shaded surface TOWARD the light source.
    // The BRDF and the directional shadow camera use this same convention.
    glm::vec3 direction{ 0.3f, 0.8f, 0.2f };
    float intensity = 2.6f;
    glm::vec3 color{ 1.0f, 0.94f, 0.84f };
    float _pad0 = 0.0f;
};

struct DebugOverlayFrameData {
    static constexpr std::size_t HistoryCapacity = 120;

    bool visible = false;
    float frameTimeMs = 0.0f;
    float fps = 0.0f;
    float p95FrameTimeMs = 0.0f;
    std::array<float, HistoryCapacity> frameTimeHistoryMs{};
    std::uint32_t historyCount = 0;
    std::uint32_t historyWriteIndex = 0;
};

struct RenderScene {
    RenderCameraData camera{};
    DirectionalLight sun{};
    float exposure = 0.88f;
    float timeSeconds = 0.0f;
    // Runtime renderer diagnostic: 0=normal, 1=cascade index, 2=raw sun shadow, 3=GTAO.
    uint32_t shadowDebugMode = 0;
    DebugOverlayFrameData debugOverlay{};
    std::vector<glm::mat4> transforms;
    std::vector<DrawItem> draws;

    void clear()
    {
        transforms.clear();
        draws.clear();
    }
};

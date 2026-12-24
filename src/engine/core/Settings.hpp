#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Engine {
enum class PresentMode {
    Vsync,
    Mailbox,
    Immediate,
};

enum class WeatherMode {
    Auto,
    Clear,
    Storm,
    Thunder,
};

enum class VolumetricLight {
    Off,
    Low,
    High,
};

struct GraphicsSettings {
    int viewDistanceChunks = 10;
    int msaaSamples = 4;
    int shadowResolution = 2048;
    PresentMode presentMode = PresentMode::Mailbox;
    float renderScale = 1.0f;
    bool caveCulling = true;
    bool shadowStagger = true;
    bool dynamicResolution = false;
    int targetFps = 60;
    bool bloom = true;
    float bloomStrength = 0.30f;
    float ambientOcclusion = 0.85f;
    bool reflections = true;
    bool temporalAa = true;
    WeatherMode weather = WeatherMode::Auto;
    float windStrength = 1.0f;
    float lightningFlash = 1.0f;
    float viewBobbing = 0.5f;
    float soundVolume = 0.7f;
    float weatherVolume = 0.8f;
    VolumetricLight volumetricLight = VolumetricLight::Low;
    float hazeAmount = 1.0f;
    float fieldOfView = 70.0f;
    float mouseSensitivity = 1.0f;
    float interfaceScale = 0.0f;
    bool fullscreen = false;

    friend bool operator==(const GraphicsSettings&, const GraphicsSettings&) = default;
};

inline constexpr int kMinViewDistanceChunks = 2;
inline constexpr int kMaxViewDistanceChunks = 32;

inline constexpr int kSettingsVersion = 5;

struct SettingsParseResult {
    GraphicsSettings settings;
    std::vector<std::string> warnings;
    bool upgraded = false;
};

SettingsParseResult parseSettings(std::string_view text);

std::string formatSettings(const GraphicsSettings& settings);

SettingsParseResult loadSettingsFile(const std::string& path);
bool saveSettingsFile(const std::string& path, const GraphicsSettings& settings);
}

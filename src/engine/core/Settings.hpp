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

enum class TextureFilter {
    Smooth,
    Pixelated,
};

enum class WeatherMode {
    Auto,
    Clear,
    Storm,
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
    int anisotropy = 8;
    TextureFilter textureFilter = TextureFilter::Pixelated;
    bool caveCulling = true;
    bool shadowStagger = true;
    bool dynamicResolution = false;
    int targetFps = 60;
    bool bloom = true;
    float bloomStrength = 0.30f;
    float vignette = 0.12f;
    WeatherMode weather = WeatherMode::Auto;
    VolumetricLight volumetricLight = VolumetricLight::Low;
    float hazeAmount = 1.0f;

    friend bool operator==(const GraphicsSettings&, const GraphicsSettings&) = default;
};

inline constexpr int kMinViewDistanceChunks = 2;
inline constexpr int kMaxViewDistanceChunks = 32;

inline constexpr int kSettingsVersion = 2;

struct SettingsParseResult {
    GraphicsSettings settings;
    std::vector<std::string> warnings;
    bool upgraded = false;
};

SettingsParseResult parseSettings(std::string_view text);

std::string formatSettings(const GraphicsSettings& settings);

SettingsParseResult loadSettingsFile(const std::string& path);
}

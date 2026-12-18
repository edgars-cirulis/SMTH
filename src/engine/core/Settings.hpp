#pragma once

#include <string>
#include <string_view>
#include <vector>

namespace Engine {

enum class PresentMode {
    Vsync,      // Waits for the display; never tears.
    Mailbox,    // Newest frame wins; no tearing and low latency. Falls back to vsync.
    Immediate,  // No waiting; may tear. Falls back to mailbox, then vsync.
};

enum class TextureFilter {
    Smooth,     // Close-up blocks are blurred between texels.
    Pixelated,  // Close-up blocks keep hard texel edges, like Minecraft.
};

// Everything the player can trade between looks and speed. Read once at start-up
// from settings.ini, which sits next to the executable.
struct GraphicsSettings {
    // Chunks of 16 blocks loaded in every direction.
    int viewDistanceChunks = 10;
    // Samples per pixel for the scene; the nearest supported count is used.
    int msaaSamples = 4;
    // Edge of every shadow cascade, in texels.
    int shadowResolution = 2048;
    PresentMode presentMode = PresentMode::Mailbox;
    // Scene resolution relative to the window; the result is scaled to fit.
    float renderScale = 1.0f;
    // Samples for texture filtering at a slant; 1 is off.
    int anisotropy = 8;
    TextureFilter textureFilter = TextureFilter::Pixelated;
    bool bloom = true;
    float bloomStrength = 0.30f;
    // Darkening of the screen corners, 0 to 1.
    float vignette = 0.12f;

    friend bool operator==(const GraphicsSettings&, const GraphicsSettings&) = default;
};

inline constexpr int kMinViewDistanceChunks = 2;
inline constexpr int kMaxViewDistanceChunks = 32;

// Version 2 made "pixelated" the default texture filter, like Minecraft. A file without a
// settings_version line that sets texture_filter comes from the older game, which wrote "smooth"
// into every file it made, so that value is replaced.
inline constexpr int kSettingsVersion = 2;

struct SettingsParseResult {
    GraphicsSettings settings;
    // One line per problem; the setting concerned keeps a valid value.
    std::vector<std::string> warnings;
    // The file is from an older version of the game and settings were changed to the new defaults.
    bool upgraded = false;
};

// Reads `key = value` lines. '#' and ';' start comments. Unknown keys, values
// that do not parse and values out of range are reported and replaced.
SettingsParseResult parseSettings(std::string_view text);

// The settings as a commented file that parseSettings() reads back unchanged.
std::string formatSettings(const GraphicsSettings& settings);

// Reads the file, or returns the defaults if it does not exist. If it is
// missing, tries to write the defaults there so that it can be found and edited.
// An older file is kept as <path>.old and replaced by one in the current format.
SettingsParseResult loadSettingsFile(const std::string& path);

}  // namespace Engine

#include "Settings.hpp"

#include <algorithm>
#include <cctype>
#include <cerrno>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace Engine {
namespace {
std::string lower(std::string_view text)
{
    std::string result(text);
    std::transform(result.begin(), result.end(), result.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return result;
}

std::string_view trim(std::string_view text)
{
    const auto space = [](unsigned char c) { return std::isspace(c) != 0; };
    while (!text.empty() && space(static_cast<unsigned char>(text.front())))
        text.remove_prefix(1);
    while (!text.empty() && space(static_cast<unsigned char>(text.back())))
        text.remove_suffix(1);
    return text;
}

bool parseInt(const std::string& text, int& out)
{
    if (text.empty())
        return false;
    char* end = nullptr;
    errno = 0;
    const long value = std::strtol(text.c_str(), &end, 10);
    if (errno != 0 || end != text.c_str() + text.size() || value < -1'000'000 || value > 1'000'000)
        return false;
    out = static_cast<int>(value);
    return true;
}

bool parseFloat(const std::string& text, float& out)
{
    if (text.empty())
        return false;
    char* end = nullptr;
    errno = 0;
    const double value = std::strtod(text.c_str(), &end);
    if (errno != 0 || end != text.c_str() + text.size() || !std::isfinite(value))
        return false;
    out = static_cast<float>(value);
    return true;
}

bool parseBool(const std::string& text, bool& out)
{
    if (text == "on" || text == "true" || text == "yes" || text == "1") {
        out = true;
        return true;
    }
    if (text == "off" || text == "false" || text == "no" || text == "0") {
        out = false;
        return true;
    }
    return false;
}

std::string number(float value)
{
    char buffer[32];
    std::snprintf(buffer, sizeof buffer, "%.3f", static_cast<double>(value));
    std::string text = buffer;
    while (text.size() > 3 && text.back() == '0' && text[text.size() - 2] != '.')
        text.pop_back();
    return text;
}

class Reader {
   public:
    Reader(GraphicsSettings& settings, std::vector<std::string>& warnings) : settings(settings), warnings(warnings) {}

    int version = 1;
    bool retiredKey = false;
    bool versionStated = false;

    void line(int index, std::string_view key, const std::string& value)
    {
        lineNumber = index;
        currentKey = key;
        if (key == "settings_version") {
            integer(value, version, 1, kSettingsVersion);
            versionStated = true;
        } else if (key == "view_distance")
            integer(value, settings.viewDistanceChunks, kMinViewDistanceChunks, kMaxViewDistanceChunks);
        else if (key == "msaa")
            choice(value, settings.msaaSamples, { 1, 2, 4, 8 });
        else if (key == "shadow_resolution")
            multiple(value, settings.shadowResolution, 512, 8192);
        else if (key == "present_mode")
            present(value);
        else if (key == "render_scale")
            real(value, settings.renderScale, 0.5f, 2.0f);
        else if (key == "anisotropy" || key == "texture_filter" || key == "vignette")
            retiredKey = true;
        else if (key == "cave_culling")
            flag(value, settings.caveCulling);
        else if (key == "shadow_stagger")
            flag(value, settings.shadowStagger);
        else if (key == "dynamic_resolution")
            flag(value, settings.dynamicResolution);
        else if (key == "target_fps")
            integer(value, settings.targetFps, 20, 360);
        else if (key == "bloom")
            flag(value, settings.bloom);
        else if (key == "bloom_strength")
            real(value, settings.bloomStrength, 0.0f, 1.0f);
        else if (key == "ambient_occlusion")
            real(value, settings.ambientOcclusion, 0.0f, 1.0f);
        else if (key == "reflections")
            flag(value, settings.reflections);
        else if (key == "temporal_aa")
            flag(value, settings.temporalAa);
        else if (key == "weather")
            weather(value);
        else if (key == "wind")
            real(value, settings.windStrength, 0.0f, 2.0f);
        else if (key == "lightning_flash")
            real(value, settings.lightningFlash, 0.0f, 1.0f);
        else if (key == "view_bobbing")
            real(value, settings.viewBobbing, 0.0f, 1.0f);
        else if (key == "sound_volume")
            real(value, settings.soundVolume, 0.0f, 1.0f);
        else if (key == "weather_volume")
            real(value, settings.weatherVolume, 0.0f, 1.0f);
        else if (key == "volumetric_light")
            volumetric(value);
        else if (key == "haze")
            real(value, settings.hazeAmount, 0.0f, 3.0f);
        else if (key == "field_of_view")
            real(value, settings.fieldOfView, 50.0f, 110.0f);
        else if (key == "mouse_sensitivity")
            real(value, settings.mouseSensitivity, 0.1f, 3.0f);
        else if (key == "interface_scale")
            real(value, settings.interfaceScale, 0.0f, 3.0f);
        else if (key == "fullscreen")
            flag(value, settings.fullscreen);
        else if (key == "far_terrain") {
        } else
            warn("unknown setting '" + std::string(key) + "'");
    }

   private:
    void warn(const std::string& message) { warnings.push_back("settings.ini line " + std::to_string(lineNumber) + ": " + message); }

    void integer(const std::string& value, int& target, int minimum, int maximum)
    {
        int parsed = 0;
        if (!parseInt(value, parsed)) {
            warn(currentKey + " needs a whole number, got '" + value + "'");
            return;
        }
        if (parsed < minimum || parsed > maximum) {
            warn(currentKey + " " + std::to_string(parsed) + " is outside " + std::to_string(minimum) + " to " + std::to_string(maximum));
            parsed = std::clamp(parsed, minimum, maximum);
        }
        target = parsed;
    }

    void choice(const std::string& value, int& target, std::initializer_list<int> allowed)
    {
        int parsed = 0;
        if (!parseInt(value, parsed)) {
            warn(currentKey + " needs a whole number, got '" + value + "'");
            return;
        }
        if (std::find(allowed.begin(), allowed.end(), parsed) == allowed.end()) {
            std::string list;
            for (const int option : allowed)
                list += (list.empty() ? "" : ", ") + std::to_string(option);
            warn(currentKey + " " + std::to_string(parsed) + " is not one of " + list);
            return;
        }
        target = parsed;
    }

    void multiple(const std::string& value, int& target, int step, int maximum)
    {
        int parsed = 0;
        if (!parseInt(value, parsed) || parsed % step != 0) {
            warn(currentKey + " needs a multiple of " + std::to_string(step) + ", got '" + value + "'");
            return;
        }
        if (parsed < step || parsed > maximum) {
            warn(currentKey + " " + std::to_string(parsed) + " is outside " + std::to_string(step) + " to " + std::to_string(maximum));
            parsed = std::clamp(parsed, step, maximum);
        }
        target = parsed;
    }

    void real(const std::string& value, float& target, float minimum, float maximum)
    {
        float parsed = 0.0f;
        if (!parseFloat(value, parsed)) {
            warn(currentKey + " needs a number, got '" + value + "'");
            return;
        }
        if (parsed < minimum || parsed > maximum) {
            warn(currentKey + " " + value + " is outside " + number(minimum) + " to " + number(maximum));
            parsed = std::clamp(parsed, minimum, maximum);
        }
        target = parsed;
    }

    void flag(const std::string& value, bool& target)
    {
        if (!parseBool(value, target))
            warn(currentKey + " must be on or off, got '" + value + "'");
    }

    void present(const std::string& value)
    {
        if (value == "vsync")
            settings.presentMode = PresentMode::Vsync;
        else if (value == "mailbox")
            settings.presentMode = PresentMode::Mailbox;
        else if (value == "immediate")
            settings.presentMode = PresentMode::Immediate;
        else
            warn("present_mode must be vsync, mailbox or immediate, got '" + value + "'");
    }

    void weather(const std::string& value)
    {
        if (value == "auto")
            settings.weather = WeatherMode::Auto;
        else if (value == "clear")
            settings.weather = WeatherMode::Clear;
        else if (value == "storm")
            settings.weather = WeatherMode::Storm;
        else if (value == "thunder")
            settings.weather = WeatherMode::Thunder;
        else
            warn("weather must be auto, clear, storm or thunder, got '" + value + "'");
    }

    void volumetric(const std::string& value)
    {
        if (value == "off")
            settings.volumetricLight = VolumetricLight::Off;
        else if (value == "low")
            settings.volumetricLight = VolumetricLight::Low;
        else if (value == "high")
            settings.volumetricLight = VolumetricLight::High;
        else
            warn("volumetric_light must be off, low or high, got '" + value + "'");
    }

    GraphicsSettings& settings;
    std::vector<std::string>& warnings;
    int lineNumber = 0;
    std::string currentKey;
};

const char* weatherName(WeatherMode mode)
{
    switch (mode) {
        case WeatherMode::Auto:
            return "auto";
        case WeatherMode::Clear:
            return "clear";
        case WeatherMode::Storm:
            return "storm";
        case WeatherMode::Thunder:
            return "thunder";
    }
    return "auto";
}

const char* volumetricName(VolumetricLight mode)
{
    switch (mode) {
        case VolumetricLight::Off:
            return "off";
        case VolumetricLight::Low:
            return "low";
        case VolumetricLight::High:
            return "high";
    }
    return "low";
}

const char* presentName(PresentMode mode)
{
    switch (mode) {
        case PresentMode::Vsync:
            return "vsync";
        case PresentMode::Mailbox:
            return "mailbox";
        case PresentMode::Immediate:
            return "immediate";
    }
    return "mailbox";
}
}

SettingsParseResult parseSettings(std::string_view text)
{
    SettingsParseResult result;
    Reader reader(result.settings, result.warnings);

    int lineNumber = 0;
    std::size_t position = 0;
    while (position <= text.size()) {
        const std::size_t end = std::min(text.find('\n', position), text.size());
        std::string_view line = text.substr(position, end - position);
        position = end + 1;
        ++lineNumber;

        const std::size_t comment = line.find_first_of("#;");
        if (comment != std::string_view::npos)
            line = line.substr(0, comment);
        line = trim(line);
        if (line.empty())
            continue;

        const std::size_t equals = line.find('=');
        if (equals == std::string_view::npos) {
            result.warnings.push_back("settings.ini line " + std::to_string(lineNumber) + ": expected 'key = value'");
            continue;
        }
        const std::string key = lower(trim(line.substr(0, equals)));
        const std::string value = lower(trim(line.substr(equals + 1)));
        reader.line(lineNumber, key, value);
    }
    if (reader.version < kSettingsVersion && (reader.versionStated || reader.retiredKey))
        result.upgraded = true;
    return result;
}

std::string formatSettings(const GraphicsSettings& s)
{
    std::ostringstream out;
    out << "# ARKVION settings. Change them in the game under Options, or here while it is closed.\n"
           "# Delete a line to get its default. Lines starting with # are ignored.\n\n"
           "# The version of this file's format. Leave it as it is.\n"
           "settings_version = "
        << kSettingsVersion
        << "\n\n"
           "# Chunks of 16 blocks loaded in every direction (2 to 32). The biggest cost in speed and memory.\n"
        << "view_distance = " << s.viewDistanceChunks
        << "\n\n# Samples per pixel for smooth edges: 1 (off), 2, 4 or 8. The nearest one your GPU supports is used.\n"
        << "msaa = " << s.msaaSamples << "\n\n# Size of each of the four shadow maps: a multiple of 512 up to 8192.\n"
        << "shadow_resolution = " << s.shadowResolution
        << "\n\n# vsync: no tearing, waits for the display. mailbox: no tearing, lowest delay.\n"
           "# immediate: fastest, may tear.\n"
        << "present_mode = " << presentName(s.presentMode)
        << "\n\n# Resolution of the 3D scene relative to the window (0.5 to 2.0). Below 1 is faster, above 1 is sharper.\n"
        << "render_scale = " << number(s.renderScale)
        << "\n\n# Skip chunks that are hidden behind terrain, like the rock under the ground: on or off. Faster in caves and hills.\n"
        << "cave_culling = " << (s.caveCulling ? "on" : "off")
        << "\n\n# Draw the two far shadow maps less often while you stand still or turn slowly: on or off.\n"
        << "shadow_stagger = " << (s.shadowStagger ? "on" : "off")
        << "\n\n# Lower the scene resolution when frames take longer than target_fps allows, and raise it again\n"
           "# when there is time to spare: on or off. It stays between half of render_scale and render_scale.\n"
        << "dynamic_resolution = " << (s.dynamicResolution ? "on" : "off") << "\ntarget_fps = " << s.targetFps
        << "\n\n# Glow around very bright light (the sun, glowstone, glints on water): on or off, and how strong (0 to 1).\n"
        << "bloom = " << (s.bloom ? "on" : "off") << "\nbloom_strength = " << number(s.bloomStrength)
        << "\n\n# Soft shadow in corners and under roofs where light cannot reach (0 to 1). 0 turns it off.\n"
        << "ambient_occlusion = " << number(s.ambientOcclusion)
        << "\n\n# Mirror-like reflections of the scene on glass, polished blocks and wet ground: on or off.\n"
        << "reflections = " << (s.reflections ? "on" : "off")
        << "\n\n# Smooths shimmering on fine patterns and distant blocks by blending frames: on or off.\n"
        << "temporal_aa = " << (s.temporalAa ? "on" : "off")
        << "\n\n# Rain and snow. auto: fronts pass over the world from time to time (F6 changes it while playing).\n"
           "# clear: never. storm: always, wherever it can rain or snow (not in a desert).\n"
           "# thunder: always a thunderstorm with lightning wherever it can rain.\n"
        << "weather = " << weatherName(s.weather)
        << "\n\n# How strong the wind is (0 to 2). It bends plants, slants rain, drives clouds and roughens the water. 0 is still air.\n"
        << "wind = " << number(s.windStrength)
        << "\n\n# How bright the flashes of lightning light up the sky and the ground (0 to 1). 0 keeps the bolts but no flash.\n"
        << "lightning_flash = " << number(s.lightningFlash) << "\n\n# How much the view sways while walking (0 to 1). 0 keeps it still.\n"
        << "view_bobbing = " << number(s.viewBobbing)
        << "\n\n# How loud the game is (0 to 1). 0 turns sound off. M mutes it while playing.\n"
        << "sound_volume = " << number(s.soundVolume) << "\n\n# How loud rain, wind and thunder are next to everything else (0 to 1).\n"
        << "weather_volume = " << number(s.weatherVolume)
        << "\n\n# Sunbeams through the haze, found by looking for shade along every ray. off: none, and the fastest.\n"
           "# low: a few steps per pixel. high: more steps, smoother beams.\n"
        << "volumetric_light = " << volumetricName(s.volumetricLight)
        << "\n\n# How thick the haze is (0 to 3). 0 is clear air. 1 is the default. Distant terrain fades into the sky either way.\n"
        << "haze = " << number(s.hazeAmount) << "\n\n# How wide the view is, in degrees from bottom to top (50 to 110).\n"
        << "field_of_view = " << number(s.fieldOfView) << "\n\n# How far the view turns when the mouse moves (0.1 to 3).\n"
        << "mouse_sensitivity = " << number(s.mouseSensitivity)
        << "\n\n# Size of the menus and the bars on screen (0.5 to 3). 0 fits them to the window.\n"
        << "interface_scale = " << number(s.interfaceScale) << "\n\n# Fill the whole screen: on or off.\n"
        << "fullscreen = " << (s.fullscreen ? "on" : "off") << "\n";
    return out.str();
}

bool saveSettingsFile(const std::string& path, const GraphicsSettings& settings)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    out << formatSettings(settings);
    out.close();
    return static_cast<bool>(out);
}

SettingsParseResult loadSettingsFile(const std::string& path)
{
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        SettingsParseResult defaults;
        if (std::ofstream out(path, std::ios::binary); out)
            out << formatSettings(defaults.settings);
        return defaults;
    }
    std::ostringstream text;
    text << file.rdbuf();
    file.close();
    SettingsParseResult result = parseSettings(text.str());
    if (result.upgraded) {
        std::error_code ignored;
        std::filesystem::rename(path, path + ".old", ignored);
        if (!ignored) {
            if (std::ofstream out(path, std::ios::binary); out)
                out << formatSettings(result.settings);
        }
    }
    return result;
}
}

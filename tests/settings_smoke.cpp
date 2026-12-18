// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/core/Settings.hpp"

#include <cassert>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

using namespace Engine;

namespace {
bool mentions(const SettingsParseResult& result, const char* text)
{
    for (const std::string& warning : result.warnings)
        if (warning.find(text) != std::string::npos)
            return true;
    return false;
}
}  // namespace

int main()
{
    // Nothing to read means the defaults, without complaints.
    {
        const SettingsParseResult result = parseSettings("");
        assert(result.settings == GraphicsSettings{} && result.warnings.empty());
        const SettingsParseResult comments = parseSettings("# only a comment\n\n   ; another\n");
        assert(comments.settings == GraphicsSettings{} && comments.warnings.empty());
    }

    // Every key, with spacing, case and comments.
    {
        const SettingsParseResult result = parseSettings(
            "View_Distance = 16   # far\n"
            "msaa=8\n"
            "  shadow_resolution = 4096\r\n"
            "present_mode = IMMEDIATE\n"
            "render_scale = 0.75\n"
            "anisotropy = 16\n"
            "texture_filter = pixelated\n"
            "bloom = off\n"
            "bloom_strength = 0.5\n"
            "vignette = 0.25\n"
            "far_terrain = no\n");  // A line from the version that still had the distant terrain is accepted and ignored.
        assert(result.warnings.empty());
        const GraphicsSettings& s = result.settings;
        assert(s.viewDistanceChunks == 16 && s.msaaSamples == 8 && s.shadowResolution == 4096);
        assert(s.presentMode == PresentMode::Immediate && std::abs(s.renderScale - 0.75f) < 1e-6f);
        assert(s.anisotropy == 16 && s.textureFilter == TextureFilter::Pixelated && !s.bloom);
        assert(std::abs(s.bloomStrength - 0.5f) < 1e-6f && std::abs(s.vignette - 0.25f) < 1e-6f);
    }

    // Out of range values are clamped and reported; the rest still loads.
    {
        const SettingsParseResult result = parseSettings("view_distance = 500\nrender_scale = 9\nvignette = -2\nbloom_strength = 0.4\n");
        assert(result.settings.viewDistanceChunks == kMaxViewDistanceChunks);
        assert(result.settings.renderScale == 2.0f && result.settings.vignette == 0.0f);
        assert(std::abs(result.settings.bloomStrength - 0.4f) < 1e-6f);
        assert(result.warnings.size() == 3 && mentions(result, "line 1") && mentions(result, "view_distance"));
        assert(parseSettings("view_distance = 0\n").settings.viewDistanceChunks == kMinViewDistanceChunks);
    }

    // Values that are not allowed keep the default.
    {
        const GraphicsSettings defaults;
        const SettingsParseResult result = parseSettings(
            "msaa = 3\n"
            "shadow_resolution = 1000\n"
            "anisotropy = 32\n"
            "present_mode = fast\n"
            "texture_filter = crisp\n"
            "bloom = maybe\n"
            "render_scale = big\n"
            "view_distance = 1.5\n"
            "colour = red\n"
            "no equals sign\n");
        assert(result.settings == defaults);
        assert(result.warnings.size() == 10);
        assert(mentions(result, "line 1") && mentions(result, "line 10") && mentions(result, "unknown setting 'colour'"));
    }

    // The generated file reads back unchanged, for the defaults and for other values.
    {
        const GraphicsSettings defaults;
        assert(parseSettings(formatSettings(defaults)).settings == defaults);
        assert(parseSettings(formatSettings(defaults)).warnings.empty());

        GraphicsSettings other;
        other.viewDistanceChunks = 24;
        other.msaaSamples = 2;
        other.shadowResolution = 1024;
        other.presentMode = PresentMode::Vsync;
        other.renderScale = 1.5f;
        other.anisotropy = 4;
        other.textureFilter = TextureFilter::Smooth;
        other.bloom = false;
        other.bloomStrength = 0.75f;
        other.vignette = 0.0f;
        const SettingsParseResult again = parseSettings(formatSettings(other));
        assert(again.warnings.empty() && again.settings == other && !again.upgraded);
    }

    // Pixelated is the default. A file from before settings_version that sets the filter carries the
    // old default "smooth" and is upgraded; a current file keeps the player's choice.
    {
        assert(GraphicsSettings{}.textureFilter == TextureFilter::Pixelated);
        const SettingsParseResult old = parseSettings("msaa = 2\ntexture_filter = smooth\n");
        assert(old.upgraded && old.settings.textureFilter == TextureFilter::Pixelated && old.settings.msaaSamples == 2);
        const SettingsParseResult current = parseSettings("settings_version = 2\ntexture_filter = smooth\n");
        assert(!current.upgraded && current.settings.textureFilter == TextureFilter::Smooth && current.warnings.empty());
        assert(!parseSettings("msaa = 2\n").upgraded);
        assert(mentions(parseSettings("settings_version = 9\n"), "settings_version"));
    }

    // Files: a missing one is created with the defaults; an existing one is read.
    {
        const std::filesystem::path directory = std::filesystem::temp_directory_path() / "csos_settings_smoke";
        std::filesystem::create_directories(directory);
        const std::string path = (directory / "settings.ini").string();
        std::filesystem::remove(path);

        const SettingsParseResult created = loadSettingsFile(path);
        assert(created.settings == GraphicsSettings{} && created.warnings.empty());
        assert(std::filesystem::exists(path));

        {
            std::ofstream out(path, std::ios::binary);
            out << "msaa = 2\nbloom = off\n";
        }
        const SettingsParseResult edited = loadSettingsFile(path);
        assert(edited.settings.msaaSamples == 2 && !edited.settings.bloom && edited.warnings.empty());

        // An old file is kept as settings.ini.old and replaced by one in the current format.
        {
            std::ofstream out(path, std::ios::binary);
            out << "msaa = 2\ntexture_filter = smooth\n";
        }
        const SettingsParseResult upgraded = loadSettingsFile(path);
        assert(upgraded.upgraded && upgraded.settings.textureFilter == TextureFilter::Pixelated);
        assert(std::filesystem::exists(path + ".old"));
        const SettingsParseResult rewritten = loadSettingsFile(path);
        assert(!rewritten.upgraded && rewritten.settings == upgraded.settings && rewritten.warnings.empty());
        std::filesystem::remove_all(directory);
    }

    std::cout << "Settings smoke passed\n";
    return 0;
}

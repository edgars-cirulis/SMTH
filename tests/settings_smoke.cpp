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
}

int main()
{
    {
        const SettingsParseResult result = parseSettings("");
        assert(result.settings == GraphicsSettings{} && result.warnings.empty());
        const SettingsParseResult comments = parseSettings("# only a comment\n\n   ; another\n");
        assert(comments.settings == GraphicsSettings{} && comments.warnings.empty());
    }

    {
        const SettingsParseResult result = parseSettings(
            "View_Distance = 16   # far\n"
            "msaa=8\n"
            "  shadow_resolution = 4096\r\n"
            "present_mode = IMMEDIATE\n"
            "render_scale = 0.75\n"
            "anisotropy = 16\n"
            "texture_filter = pixelated\n"
            "cave_culling = off\n"
            "shadow_stagger = off\n"
            "dynamic_resolution = on\n"
            "target_fps = 144\n"
            "bloom = off\n"
            "bloom_strength = 0.5\n"
            "vignette = 0.25\n"
            "far_terrain = no\n");
        assert(result.warnings.empty());
        const GraphicsSettings& s = result.settings;
        assert(s.viewDistanceChunks == 16 && s.msaaSamples == 8 && s.shadowResolution == 4096);
        assert(s.presentMode == PresentMode::Immediate && std::abs(s.renderScale - 0.75f) < 1e-6f);
        assert(s.anisotropy == 16 && s.textureFilter == TextureFilter::Pixelated && !s.bloom && !s.caveCulling);
        assert(!s.shadowStagger && s.dynamicResolution && s.targetFps == 144);
        assert(GraphicsSettings{}.shadowStagger && !GraphicsSettings{}.dynamicResolution && GraphicsSettings{}.targetFps == 60);
        assert(mentions(parseSettings("target_fps = 5\n"), "target_fps"));
        assert(std::abs(s.bloomStrength - 0.5f) < 1e-6f && std::abs(s.vignette - 0.25f) < 1e-6f);
    }

    {
        const SettingsParseResult result = parseSettings("view_distance = 500\nrender_scale = 9\nvignette = -2\nbloom_strength = 0.4\n");
        assert(result.settings.viewDistanceChunks == kMaxViewDistanceChunks);
        assert(result.settings.renderScale == 2.0f && result.settings.vignette == 0.0f);
        assert(std::abs(result.settings.bloomStrength - 0.4f) < 1e-6f);
        assert(result.warnings.size() == 3 && mentions(result, "line 1") && mentions(result, "view_distance"));
        assert(parseSettings("view_distance = 0\n").settings.viewDistanceChunks == kMinViewDistanceChunks);
    }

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
        other.caveCulling = false;
        other.shadowStagger = false;
        other.dynamicResolution = true;
        other.targetFps = 90;
        other.bloom = false;
        other.bloomStrength = 0.75f;
        other.vignette = 0.0f;
        other.weather = WeatherMode::Storm;
        other.volumetricLight = VolumetricLight::High;
        other.hazeAmount = 0.5f;
        const SettingsParseResult again = parseSettings(formatSettings(other));
        assert(again.warnings.empty() && again.settings == other && !again.upgraded);
    }

    {
        assert(GraphicsSettings{}.weather == WeatherMode::Auto);
        assert(GraphicsSettings{}.volumetricLight == VolumetricLight::Low && GraphicsSettings{}.hazeAmount == 1.0f);
        assert(parseSettings("volumetric_light = off\n").settings.volumetricLight == VolumetricLight::Off);
        assert(parseSettings("volumetric_light = high\n").settings.volumetricLight == VolumetricLight::High);
        assert(parseSettings("haze = 0.25\n").settings.hazeAmount == 0.25f);
        const SettingsParseResult badVolumetric = parseSettings("volumetric_light = ultra\nhaze = 9\n");
        assert(badVolumetric.warnings.size() == 2 && badVolumetric.settings.volumetricLight == VolumetricLight::Low);
        assert(badVolumetric.settings.hazeAmount == 3.0f);
        assert(parseSettings("weather = clear\n").settings.weather == WeatherMode::Clear);
        assert(parseSettings("weather = storm\n").settings.weather == WeatherMode::Storm);
        const SettingsParseResult bad = parseSettings("weather = hail\n");
        assert(bad.warnings.size() == 1 && bad.settings.weather == WeatherMode::Auto);
    }

    {
        assert(GraphicsSettings{}.textureFilter == TextureFilter::Pixelated);
        const SettingsParseResult old = parseSettings("msaa = 2\ntexture_filter = smooth\n");
        assert(old.upgraded && old.settings.textureFilter == TextureFilter::Pixelated && old.settings.msaaSamples == 2);
        const SettingsParseResult current = parseSettings("settings_version = 2\ntexture_filter = smooth\n");
        assert(!current.upgraded && current.settings.textureFilter == TextureFilter::Smooth && current.warnings.empty());
        assert(!parseSettings("msaa = 2\n").upgraded);
        assert(mentions(parseSettings("settings_version = 9\n"), "settings_version"));
    }

    {
        const std::filesystem::path directory = std::filesystem::temp_directory_path() / "csos_settings_smoke";
        std::filesystem::create_directories(directory);
        const std::string path = (directory / "settings.ini").string();
        std::error_code ignored;
        std::filesystem::remove(path, ignored);

        const SettingsParseResult created = loadSettingsFile(path);
        assert(created.settings == GraphicsSettings{} && created.warnings.empty());
        assert(std::filesystem::exists(path));

        {
            std::ofstream out(path, std::ios::binary);
            out << "msaa = 2\nbloom = off\n";
        }
        const SettingsParseResult edited = loadSettingsFile(path);
        assert(edited.settings.msaaSamples == 2 && !edited.settings.bloom && edited.warnings.empty());

        {
            std::ofstream out(path, std::ios::binary);
            out << "msaa = 2\ntexture_filter = smooth\n";
        }
        const SettingsParseResult upgraded = loadSettingsFile(path);
        assert(upgraded.upgraded && upgraded.settings.textureFilter == TextureFilter::Pixelated);
        assert(std::filesystem::exists(path + ".old"));
        const SettingsParseResult rewritten = loadSettingsFile(path);
        assert(!rewritten.upgraded && rewritten.settings == upgraded.settings && rewritten.warnings.empty());
        std::filesystem::remove_all(directory, ignored);
    }

    std::cout << "Settings smoke passed\n";
    return 0;
}

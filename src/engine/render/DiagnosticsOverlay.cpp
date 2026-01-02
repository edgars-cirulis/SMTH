#include "DiagnosticsOverlay.hpp"

#include "ShadowCascades.hpp"
#include "engine/gfx/TextureStreamingPolicy.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace Engine::Render {
namespace {
constexpr Color kPanel{ 0.018f, 0.025f, 0.040f, 0.88f };
constexpr Color kHeader{ 0.045f, 0.085f, 0.125f, 0.96f };
constexpr Color kGraphBackground{ 0.045f, 0.060f, 0.078f, 0.98f };
constexpr Color kGraphGuide{ 0.50f, 0.66f, 0.95f, 0.72f };
constexpr Color kSection{ 0.30f, 0.82f, 0.95f, 1.0f };
constexpr Color kBody{ 0.86f, 0.91f, 0.96f, 1.0f };
constexpr Color kMuted{ 0.56f, 0.66f, 0.75f, 1.0f };
constexpr Color kGood{ 0.40f, 0.92f, 0.62f, 1.0f };
constexpr Color kWarning{ 1.0f, 0.76f, 0.34f, 1.0f };
constexpr Color kBad{ 1.0f, 0.39f, 0.36f, 1.0f };

constexpr float kPanelX = 12.0f;
constexpr float kPanelY = 12.0f;
constexpr float kPanelWidth = 560.0f;
constexpr float kPanelHeight = 588.0f;
constexpr float kPadding = 12.0f;
constexpr float kTextScale = 1.42f;
constexpr float kRowHeight = 16.0f;

constexpr float kFrameBudgetMs = 1000.0f / 60.0f;
constexpr float kSlowFrameMs = 25.0f;
constexpr float kGraphMaxMs = 40.0f;

void drawFrameGraph(OverlayCanvas& canvas, const FrameStats& frames)
{
    constexpr float x = kPanelX + kPadding;
    constexpr float y = kPanelY + 82.0f;
    constexpr float width = kPanelWidth - 2.0f * kPadding;
    constexpr float height = 31.0f;
    constexpr float usableHeight = height - 3.0f;
    constexpr float slotWidth = width / float(FrameStats::kCapacity);
    constexpr float barWidth = std::max(1.0f, slotWidth - 1.0f);

    canvas.rect(x, y, width, height, kGraphBackground);
    for (std::size_t i = 0; i < frames.size(); ++i) {
        const float ms = std::clamp(frames.sample(i), 0.0f, kGraphMaxMs);
        const float barHeight = std::max(1.0f, (ms / kGraphMaxMs) * usableHeight);
        const Color color = ms <= kFrameBudgetMs ? kGood : (ms <= kSlowFrameMs ? kWarning : kBad);
        canvas.rect(x + float(i) * slotWidth, y + height - barHeight - 1.0f, barWidth, barHeight, color);
    }
    canvas.rect(x, y + height - (kFrameBudgetMs / kGraphMaxMs) * usableHeight, width, 0.8f, kGraphGuide);
}

const char* debugViewName(DebugView view)
{
    switch (view) {
        case DebugView::Cascades:
            return "CASCADE";
        case DebugView::Shadow:
            return "SHADOW";
        case DebugView::Off:
            break;
    }
    return "NORMAL";
}

int chunkOf(double blockPosition)
{
    return Voxel::floorDiv(static_cast<int>(std::floor(blockPosition)), Voxel::ChunkSize);
}

double thousands(std::size_t count)
{
    return static_cast<double>(count) / 1000.0;
}
}

void drawDiagnosticsOverlay(OverlayCanvas& canvas, const DiagnosticsData& data)
{
    const FrameStats& frames = data.request.frames;
    const PlayerDiagnostics& player = data.request.player;
    const GeometryStats& geometry = data.geometry;
    const Voxel::ChunkManagerDebugStats& world = data.world;

    canvas.rect(kPanelX, kPanelY, kPanelWidth, kPanelHeight, kPanel);
    canvas.rect(kPanelX, kPanelY, kPanelWidth, 28.0f, kHeader);
    canvas.text(kPanelX + kPadding, kPanelY + 8.0f, "DEBUG", kTextScale, kSection);
    canvas.text(kPanelX + kPanelWidth - 68.0f, kPanelY + 8.0f, "F3 HIDE", kTextScale, kMuted);

    float lineY = kPanelY + 39.0f;
    const auto line = [&](Color color, const std::string& value) {
        canvas.text(kPanelX + kPadding, lineY, value, kTextScale, color);
        lineY += kRowHeight;
    };

    line(kSection, "PERFORMANCE");
    line(kGood, std::format("FPS {:.1f}   FRAME {:.2f} MS   P95 {:.2f} MS", frames.fps(), frames.latestMs(), frames.p95Ms()));
    drawFrameGraph(canvas, frames);

    lineY = kPanelY + 120.0f;
    line(kSection, "RENDER");
    line(kBody, std::format("RES {} X {}   SCENE {} X {}   {}X MSAA", data.width, data.height, data.sceneWidth, data.sceneHeight,
                            data.msaaSamples));
    line(kBody, std::format("DRAWS {} + {} WATER + {} SHADOW", geometry.visibleDraws, geometry.waterDraws, geometry.shadowDraws));
    line(kBody, std::format("CHUNKS VISIBLE {} / GPU {} / ACTIVE {}", geometry.visibleChunks, geometry.residentChunks, world.activeChunks));
    line(kBody, std::format("TRIANGLES {:.1f}K VISIBLE / {:.1f}K RESIDENT", thousands(geometry.visibleTriangles),
                            thousands(geometry.residentTriangles)));
    line(kMuted, std::format("HIDDEN {} CHUNKS   FACING AWAY {:.1f}K TRIS", geometry.occludedChunks, thousands(geometry.culledTriangles)));
    line(kBody, std::format("VERTICES {:.1f}K VISIBLE / {:.1f}K RESIDENT", thousands(geometry.visibleVertices),
                            thousands(geometry.residentVertices)));
    line(kMuted,
         std::format("MESH MEMORY {:.2f} MB IN {} BUFFERS OF {:.0f} MB", static_cast<double>(geometry.residentBytes) / (1024.0 * 1024.0),
                     geometry.arenaPages, static_cast<double>(geometry.arenaBytes) / (1024.0 * 1024.0)));
    if (data.gpu.valid) {
        line(kMuted,
             std::format("GPU MS TOTAL {:.2f}   SHADOW {:.2f}   SCENE {:.2f}", data.gpu.totalMs, data.gpu.shadowMs, data.gpu.sceneMs));
        line(kMuted, std::format("       VOXELS {:.2f}   SKY {:.2f}   WATER {:.2f}", data.gpu.voxelsMs, data.gpu.skyMs, data.gpu.waterMs));
        line(kMuted, std::format("       BLOOM {:.2f}   FINAL {:.2f}", data.gpu.bloomMs, data.gpu.compositeMs));
    } else {
        line(kMuted, "GPU MS NOT AVAILABLE");
        line(kMuted, "");
    }

    line(kSection, "STREAMING / WORLD");
    line(kBody, std::format("ACTIVE CHUNKS {}   CACHED {}   DIRTY {}", world.activeChunks, world.cachedChunks, world.dirtyChunks));
    line(kBody, std::format("NON-AIR BLOCKS {}", world.activeBlocks));
    line(kMuted, std::format("MESH Q {}   RUN {}   DONE {}   WORKERS {}", world.queuedMeshJobs, world.runningMeshJobs,
                             world.completedMeshJobs, world.workerCount));

    line(kSection, "CAMERA");
    const glm::dvec3& position = player.position;
    line(kBody, std::format("POSITION X {:.2f} Y {:.2f} Z {:.2f}", position.x, position.y, position.z));
    line(kBody, std::format("CHUNK {}, {}, {}   FOV {:.1f} DEG", chunkOf(position.x), chunkOf(position.y), chunkOf(position.z),
                            glm::degrees(data.fovRadians)));
    line(kMuted, std::format("GPU {}", data.gpuName.substr(0, 52)));
    line(kSection, std::format("SHADOWS {}-CASCADE CSM   F8 VIEW: {}", kShadowCascadeCount, debugViewName(data.debugView)));
    line(kMuted, std::format("TEXTURE ATLAS MIP {}/{} RESIDENT", data.residentMip, Gfx::kTextureMipLevelCount - 1));
    line(kMuted, std::format("SHADOW MAPS DRAWN {}/{}   F8 CYCLES VIEWS", data.geometry.shadowCascadesDrawn, kShadowCascadeCount));

    line(kSection, "INPUT");
    line(player.inputFocused ? kGood : kWarning, std::format("FOCUS {}   MOUSE {}   GROUND {}", player.inputFocused ? "YES" : "NO",
                                                             player.mouseCaptured ? "LOCKED" : "FREE", player.grounded ? "YES" : "NO"));
    line(kBody, std::format("KEYS W{:d} A{:d} S{:d} D{:d} SPACE{:d} SHIFT{:d} CTRL{:d}", player.keyForward, player.keyLeft, player.keyBack,
                            player.keyRight, player.keyJump, player.keySneak, player.keySprint));
    line(kMuted, std::format("MOVE {:.2f} M/S   VY {:.2f}   {}", player.horizontalSpeed, player.verticalSpeed,
                             player.flying ? "FLYING" : (player.sneaking ? "SNEAKING" : (player.sprinting ? "SPRINTING" : "WALKING"))));
    line(kMuted, "WASD MOVE  SPACE JUMP, TWICE: FLY  SHIFT SNEAK  CTRL SPRINT");
    line(kMuted, "ESC RELEASE MOUSE  E INVENTORY  C ZOOM");
    line(kMuted, "LEFT BREAK  RIGHT PLACE  MIDDLE PICK  1-9 OR WHEEL");
    const int minutesOfDay = static_cast<int>(player.timeOfDayHours * 60.0f) % (24 * 60);
    line(kMuted, std::format("TIME {:02d}:{:02d}   [ ] CHANGE TIME  P PAUSE", minutesOfDay / 60, minutesOfDay % 60));
    const char* mode = player.weatherMode == WeatherMode::Auto ? "AUTO" : (player.weatherMode == WeatherMode::Clear ? "CLEAR" : "STORM");
    line(kMuted, std::format("WEATHER {}  RAIN {:.2f} SNOW {:.2f} WET {:.2f}  F6 CHANGES", mode, player.weather.rain, player.weather.snow,
                             player.weather.wetness));
}
}

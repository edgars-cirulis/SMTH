
#include "DiagnosticsOverlay.hpp"

#include "ShadowCascades.hpp"
#include "engine/gfx/TextureStreamingPolicy.hpp"

#include <algorithm>
#include <cmath>
#include <format>
#include <string>

namespace Engine::Render {

namespace {

constexpr Color kPanel{ 0.012f, 0.016f, 0.025f, 0.94f };
constexpr Color kHeader{ 0.025f, 0.036f, 0.052f, 0.98f };
constexpr Color kGraphBackground{ 0.025f, 0.035f, 0.048f, 1.0f };
constexpr Color kGraphGuide{ 0.48f, 0.62f, 0.78f, 0.65f };

constexpr Color kAccent{ 0.35f, 0.72f, 1.0f, 1.0f };
constexpr Color kBody{ 0.85f, 0.89f, 0.95f, 1.0f };
constexpr Color kMuted{ 0.48f, 0.55f, 0.65f, 1.0f };

constexpr Color kGood{ 0.35f, 0.88f, 0.60f, 1.0f };
constexpr Color kWarning{ 1.0f, 0.72f, 0.32f, 1.0f };
constexpr Color kBad{ 1.0f, 0.36f, 0.36f, 1.0f };

constexpr float kPanelX = 12.0f;
constexpr float kPanelY = 12.0f;
constexpr float kPanelWidth = 520.0f;
constexpr float kPanelHeight = 470.0f;

constexpr float kPadding = 12.0f;
constexpr float kTextScale = 1.28f;
constexpr float kRowHeight = 16.0f;
constexpr float kSectionSpacing = 18.0f;

constexpr float kFrameBudgetMs = 1000.0f / 60.0f;
constexpr float kSlowFrameMs = 25.0f;
constexpr float kGraphMaxMs = 40.0f;

void drawFrameGraph(OverlayCanvas& canvas, const FrameStats& frames, float x, float y, float width, float height)
{
    constexpr float usableHeight = 1.0f;

    const float slotWidth = width / float(FrameStats::kCapacity);
    const float barWidth = std::max(1.0f, slotWidth - 1.0f);

    canvas.rect(x, y, width, height, kGraphBackground);

    for (std::size_t i = 0; i < frames.size(); ++i) {
        const float ms = std::clamp(frames.sample(i), 0.0f, kGraphMaxMs);

        const float barHeight = std::max(1.0f, (ms / kGraphMaxMs) * (height - 3.0f));

        const Color color = ms <= kFrameBudgetMs ? kGood : ms <= kSlowFrameMs ? kWarning : kBad;

        canvas.rect(x + float(i) * slotWidth, y + height - barHeight - 1.0f, barWidth, barHeight, color);
    }

    const float guideY = y + height - (kFrameBudgetMs / kGraphMaxMs) * (height - 3.0f);

    canvas.rect(x, guideY, width, 0.8f, kGraphGuide);
}

const char* debugViewName(DebugView view)
{
    switch (view) {
        case DebugView::Cascades:
            return "CASCADES";

        case DebugView::Shadow:
            return "SHADOW";

        case DebugView::Off:
            return "NORMAL";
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

double megabytes(std::size_t bytes)
{
    return static_cast<double>(bytes) / (1024.0 * 1024.0);
}

Color frameTimeColor(float ms)
{
    if (ms <= kFrameBudgetMs)
        return kGood;

    if (ms <= kSlowFrameMs)
        return kWarning;

    return kBad;
}

}  // namespace

void drawDiagnosticsOverlay(OverlayCanvas& canvas, const DiagnosticsData& data)
{
    const FrameStats& frames = data.request.frames;
    const PlayerDiagnostics& player = data.request.player;
    const GeometryStats& geometry = data.geometry;
    const Voxel::ChunkManagerDebugStats& world = data.world;

    const float left = kPanelX + kPadding;
    const float contentWidth = kPanelWidth - kPadding * 2.0f;

    // Panel.
    canvas.rect(kPanelX, kPanelY, kPanelWidth, kPanelHeight, kPanel);

    // Header.
    canvas.rect(kPanelX, kPanelY, kPanelWidth, 30.0f, kHeader);

    canvas.rect(kPanelX, kPanelY + 29.0f, kPanelWidth, 1.0f, Color{ 0.10f, 0.16f, 0.23f, 0.8f });

    canvas.text(left, kPanelY + 8.0f, "DEBUG", kTextScale, kAccent);

    float lineY = kPanelY + 40.0f;

    const auto section = [&](const char* name) {
        canvas.text(left, lineY, name, kTextScale, kAccent);

        lineY += kSectionSpacing;
    };

    const auto line = [&](Color color, const std::string& value) {
        canvas.text(left, lineY, value, kTextScale, color);

        lineY += kRowHeight;
    };

    // ---------------------------------------------------------
    // PERFORMANCE
    // ---------------------------------------------------------

    section("PERFORMANCE");

    line(frameTimeColor(frames.latestMs()),
         std::format("{:.1f} FPS     {:.2f} ms FRAME     {:.2f} ms P95", frames.fps(), frames.latestMs(), frames.p95Ms()));

    const float graphY = lineY + 2.0f;

    drawFrameGraph(canvas, frames, left, graphY, contentWidth, 32.0f);

    lineY = graphY + 43.0f;

    // ---------------------------------------------------------
    // RENDERING
    // ---------------------------------------------------------

    section("RENDERING");

    line(kBody, std::format("RESOLUTION       {} x {}", data.width, data.height));

    line(kBody, std::format("CHUNKS           {} VISIBLE / {} RESIDENT", geometry.visibleChunks, geometry.residentChunks));

    line(kBody, std::format("TRIANGLES        {:.1f}K VISIBLE / {:.1f}K RESIDENT", thousands(geometry.visibleTriangles),
                            thousands(geometry.residentTriangles)));

    line(kBody, std::format("VERTICES         {:.1f}K VISIBLE / {:.1f}K RESIDENT", thousands(geometry.visibleVertices),
                            thousands(geometry.residentVertices)));

    line(kMuted, std::format("GEOMETRY MEMORY  {:.2f} MB", megabytes(geometry.residentBytes)));

    // ---------------------------------------------------------
    // WORLD STREAMING
    // ---------------------------------------------------------

    lineY += 2.0f;
    section("WORLD STREAMING");

    line(kBody,
         std::format("CHUNKS           {} ACTIVE / {} CACHED / {} DIRTY", world.activeChunks, world.cachedChunks, world.dirtyChunks));

    line(kBody, std::format("ACTIVE BLOCKS    {}", world.activeBlocks));

    line(kMuted, std::format("MESH JOBS        {} QUEUED / {} RUNNING / {} DONE", world.queuedMeshJobs, world.runningMeshJobs,
                             world.completedMeshJobs));

    line(kMuted, std::format("WORKERS          {}", world.workerCount));

    // ---------------------------------------------------------
    // CAMERA
    // ---------------------------------------------------------

    lineY += 2.0f;
    section("CAMERA");

    const glm::dvec3& position = player.position;

    line(kBody, std::format("POSITION         {:.2f}, {:.2f}, {:.2f}", position.x, position.y, position.z));

    line(kBody, std::format("CHUNK            {}, {}, {}", chunkOf(position.x), chunkOf(position.y), chunkOf(position.z)));

    line(kMuted, std::format("FIELD OF VIEW    {:.1f} DEG", glm::degrees(data.fovRadians)));

    // ---------------------------------------------------------
    // GPU / GRAPHICS
    // ---------------------------------------------------------

    lineY += 2.0f;
    section("GRAPHICS");

    line(kBody, std::format("GPU              {}", data.gpuName.empty() ? "Unknown" : std::string(data.gpuName)));

    line(kBody, std::format("SHADOWS          {} CASCADES / {}", kShadowCascadeCount, debugViewName(data.debugView)));

    line(kMuted, std::format("TEXTURE ATLAS    MIP {}/{} RESIDENT", data.residentMip, Gfx::kTextureMipLevelCount - 1));

    // ---------------------------------------------------------
    // PLAYER
    // ---------------------------------------------------------

    lineY += 2.0f;
    section("PLAYER");

    line(player.inputFocused ? kGood : kWarning, std::format("INPUT            {}", player.inputFocused ? "FOCUSED" : "UNFOCUSED"));

    line(kBody, std::format("STATE            {} / {}", player.grounded ? "GROUNDED" : "AIRBORNE",
                            player.mouseCaptured ? "MOUSE LOCKED" : "MOUSE FREE"));

    line(kBody, std::format("MOVEMENT         {:.2f} m/s HORIZONTAL / {:.2f} m/s VERTICAL", player.horizontalSpeed, player.verticalSpeed));

    const int minutesOfDay = static_cast<int>(player.timeOfDayHours * 60.0f) % (24 * 60);

    line(kMuted, std::format("WORLD TIME       {:02d}:{:02d}", minutesOfDay / 60, minutesOfDay % 60));
}

}  // namespace Engine::Render

#pragma once

#include "DebugText.hpp"
#include "RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Engine::Render {

// What the renderer drew this frame and what it keeps on the GPU.
struct GeometryStats {
    std::size_t visibleChunks = 0;
    std::size_t visibleTriangles = 0;
    std::size_t visibleVertices = 0;
    std::size_t residentChunks = 0;
    std::size_t residentTriangles = 0;
    std::size_t residentVertices = 0;
    std::size_t residentBytes = 0;  // In use inside the mesh buffers.
    std::size_t arenaBytes = 0;     // Reserved for them.
    std::size_t arenaPages = 0;
    // Draw commands issued this frame.
    std::size_t visibleDraws = 0;
    std::size_t waterDraws = 0;
    std::size_t shadowDraws = 0;  // All cascades together.
    // Terrain beyond the chunks.
    std::size_t distantTiles = 0;
    std::size_t distantDrawn = 0;
    std::size_t distantBytes = 0;
};

// Milliseconds the GPU spent on each part of an earlier frame, from timestamp queries.
struct GpuTimings {
    bool valid = false;
    float shadowMs = 0.0f;
    float sceneMs = 0.0f;  // The sky, the world and the multisample resolve.
    float bloomMs = 0.0f;
    float compositeMs = 0.0f;  // Tone mapping, the vignette and the overlay.
    float totalMs = 0.0f;
};

struct DiagnosticsData {
    const OverlayRequest& request;
    GeometryStats geometry;
    GpuTimings gpu;
    Voxel::ChunkManagerDebugStats world;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t sceneWidth = 0;  // The 3D scene, which render_scale sizes.
    std::uint32_t sceneHeight = 0;
    std::uint32_t msaaSamples = 1;
    float fovRadians = 0.0f;
    DebugView debugView = DebugView::Off;
    std::string_view gpuName;
    std::uint32_t residentMip = 0;
};

// The F3 panel in the top-left corner.
void drawDiagnosticsOverlay(OverlayCanvas& canvas, const DiagnosticsData& data);

}  // namespace Engine::Render

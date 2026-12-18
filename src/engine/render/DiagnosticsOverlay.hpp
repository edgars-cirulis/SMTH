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
    std::size_t residentBytes = 0;
};

struct DiagnosticsData {
    const OverlayRequest& request;
    GeometryStats geometry;
    Voxel::ChunkManagerDebugStats world;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    float fovRadians = 0.0f;
    DebugView debugView = DebugView::Off;
    std::string_view gpuName;
    std::uint32_t residentMip = 0;
};

// The F3 panel in the top-left corner.
void drawDiagnosticsOverlay(OverlayCanvas& canvas, const DiagnosticsData& data);

}  // namespace Engine::Render

#pragma once

#include "DebugText.hpp"
#include "RenderScene.hpp"
#include "engine/voxel/ChunkManager.hpp"

#include <cstddef>
#include <cstdint>
#include <string_view>

namespace Engine::Render {
struct GeometryStats {
    std::size_t visibleChunks = 0;
    std::size_t occludedChunks = 0;
    std::size_t visibleTriangles = 0;
    std::size_t culledTriangles = 0;
    std::uint32_t shadowCascadesDrawn = 0;
    std::size_t visibleVertices = 0;
    std::size_t residentChunks = 0;
    std::size_t residentTriangles = 0;
    std::size_t residentVertices = 0;
    std::size_t residentBytes = 0;
    std::size_t arenaBytes = 0;
    std::size_t arenaPages = 0;
    std::size_t visibleDraws = 0;
    std::size_t waterDraws = 0;
    std::size_t shadowDraws = 0;
};

struct GpuTimings {
    bool valid = false;
    float shadowMs = 0.0f;
    float sceneMs = 0.0f;
    float voxelsMs = 0.0f;
    float skyMs = 0.0f;
    float waterMs = 0.0f;
    float bloomMs = 0.0f;
    float compositeMs = 0.0f;
    float totalMs = 0.0f;
};

struct DiagnosticsData {
    const OverlayRequest& request;
    GeometryStats geometry;
    GpuTimings gpu;
    Voxel::ChunkManagerDebugStats world;
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    std::uint32_t sceneWidth = 0;
    std::uint32_t sceneHeight = 0;
    std::uint32_t msaaSamples = 1;
    float fovRadians = 0.0f;
    DebugView debugView = DebugView::Off;
    std::string_view gpuName;
    std::uint32_t residentMip = 0;
};

void drawDiagnosticsOverlay(OverlayCanvas& canvas, const DiagnosticsData& data);
}

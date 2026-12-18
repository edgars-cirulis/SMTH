#pragma once

#include "DebugText.hpp"
#include "RenderScene.hpp"

#include <cstdint>

namespace Engine::Render {

// The crosshair, the block hotbar and any warning. Always on screen.
void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height);

}  // namespace Engine::Render

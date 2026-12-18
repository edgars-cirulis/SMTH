#pragma once

#include "DebugText.hpp"
#include "RenderScene.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Engine::Render {

// A rectangle in window pixels, from the top-left corner.
struct HudRect {
    float x = 0.0f;
    float y = 0.0f;
    float width = 0.0f;
    float height = 0.0f;

    bool contains(float pointX, float pointY) const noexcept
    {
        return pointX >= x && pointX < x + width && pointY >= y && pointY < y + height;
    }
};

// Whole-number scale of everything on the HUD: 1 up to 1079 pixels high, 2 for full HD, and so on.
float hudScale(std::uint32_t height) noexcept;

// Where the slots of the hotbar and of the creative inventory are. The same functions place what is
// drawn and find what a click hit, so that they cannot disagree.
HudRect hotbarSlotRect(std::size_t index, std::uint32_t width, std::uint32_t height);
HudRect inventorySlotRect(std::size_t index, std::uint32_t width, std::uint32_t height);
HudRect inventoryPanelRect(std::uint32_t width, std::uint32_t height);
std::optional<std::size_t> hotbarSlotAt(float x, float y, std::uint32_t width, std::uint32_t height);
// Index into Voxel::kCreativeBlocks.
std::optional<std::size_t> inventorySlotAt(float x, float y, std::uint32_t width, std::uint32_t height);

// The crosshair, the block hotbar, the creative inventory when it is open and any warning.
void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height);

}  // namespace Engine::Render

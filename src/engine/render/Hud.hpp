#pragma once

#include "DebugText.hpp"
#include "RenderScene.hpp"

#include <cstddef>
#include <cstdint>
#include <optional>

namespace Engine::Render {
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

float hudScale(std::uint32_t height) noexcept;

HudRect hotbarSlotRect(std::size_t index, std::uint32_t width, std::uint32_t height);
HudRect inventorySlotRect(std::size_t index, std::uint32_t width, std::uint32_t height);
HudRect inventoryPanelRect(std::uint32_t width, std::uint32_t height);
HudRect inventoryTabRect(std::size_t tab, std::uint32_t width, std::uint32_t height);
std::optional<std::size_t> inventoryTabAt(float x, float y, std::uint32_t width, std::uint32_t height);
std::optional<std::size_t> hotbarSlotAt(float x, float y, std::uint32_t width, std::uint32_t height);
std::optional<std::size_t> inventorySlotAt(float x, float y, std::uint32_t width, std::uint32_t height, std::size_t tab);

void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height);
}

#include "Hud.hpp"

#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <optional>
#include <string>

namespace Engine::Render {

namespace {

constexpr Color kShade{ 0.0f, 0.0f, 0.0f, 0.65f };
constexpr Color kSlot{ 0.020f, 0.035f, 0.060f, 0.88f };
constexpr Color kSelected{ 0.96f, 0.68f, 0.27f, 1.0f };
constexpr Color kText{ 0.88f, 0.95f, 1.0f, 1.0f };
constexpr Color kAlert{ 1.0f, 0.39f, 0.36f, 1.0f };
constexpr Color kDim{ 0.006f, 0.014f, 0.030f, 0.68f };
constexpr Color kPanel{ 0.018f, 0.035f, 0.060f, 0.96f };
constexpr Color kPanelEdge{ 0.12f, 0.62f, 0.82f, 1.0f };
constexpr Color kHover{ 0.12f, 0.72f, 0.96f, 0.24f };

// Sizes at scale 1, in pixels.
constexpr float kSlotSize = 48.0f;
constexpr float kSlotGap = 4.0f;
constexpr float kIconInset = 6.0f;
constexpr float kBorder = 3.0f;
constexpr float kBottomMargin = 14.0f;
constexpr float kTextScale = 2.0f;
constexpr float kSmallTextScale = 1.0f;
constexpr float kGlyphAdvance = 6.0f;

constexpr std::size_t kInventoryColumns = 10;
constexpr float kInventorySlotSize = 44.0f;
constexpr float kInventoryPadding = 16.0f;
constexpr float kInventoryHeader = 30.0f;
constexpr float kInventoryFooter = 30.0f;

// Average colour of each atlas tile, in the order of Voxel::BlockTile.
constexpr Color kTileColors[]{
    { 0.36f, 0.65f, 0.22f }, { 0.41f, 0.39f, 0.22f }, { 0.45f, 0.33f, 0.22f }, { 0.46f, 0.46f, 0.46f }, { 0.87f, 0.83f, 0.60f },
    { 0.34f, 0.25f, 0.14f }, { 0.48f, 0.37f, 0.22f }, { 0.25f, 0.52f, 0.17f }, { 0.63f, 0.34f, 0.27f }, { 0.39f, 0.55f, 0.20f },
    { 0.25f, 0.43f, 0.87f }, { 0.94f, 0.96f, 0.98f }, { 0.62f, 0.65f, 0.72f }, { 0.72f, 0.37f, 0.12f }, { 0.18f, 0.40f, 0.29f },
    { 0.35f, 0.35f, 0.37f }, { 0.76f, 0.75f, 0.71f }, { 0.24f, 0.17f, 0.11f }, { 0.38f, 0.38f, 0.38f }, { 0.62f, 0.43f, 0.38f },
    { 0.73f, 0.49f, 0.15f }, { 0.14f, 0.14f, 0.14f }, { 0.40f, 0.38f, 0.36f }, { 0.84f, 0.79f, 0.55f }, { 0.74f, 0.36f, 0.15f },
    { 0.58f, 0.36f, 0.26f }, { 0.64f, 0.33f, 0.12f }, { 0.73f, 0.52f, 0.13f }, { 0.81f, 0.68f, 0.62f }, { 0.55f, 0.24f, 0.18f },
    { 0.29f, 0.20f, 0.14f }, { 0.61f, 0.74f, 0.93f }, { 0.51f, 0.65f, 0.89f }, { 0.42f, 0.30f, 0.13f }, { 0.43f, 0.32f, 0.20f },
    { 0.27f, 0.23f, 0.23f }, { 0.10f, 0.49f, 0.18f }, { 0.09f, 0.46f, 0.16f }, { 0.90f, 0.39f, 0.07f }, { 0.87f, 0.63f, 0.74f },
    { 0.29f, 0.18f, 0.23f }, { 0.74f, 0.74f, 0.72f }, { 0.54f, 0.54f, 0.55f }, { 0.44f, 0.45f, 0.40f }, { 0.67f, 0.62f, 0.25f },
    { 0.49f, 0.39f, 0.23f }, { 0.40f, 0.40f, 0.40f }, { 0.51f, 0.48f, 0.46f }, { 0.49f, 0.46f, 0.43f }, { 0.52f, 0.49f, 0.42f },
    { 0.44f, 0.52f, 0.52f }, { 0.40f, 0.44f, 0.51f }, { 0.50f, 0.41f, 0.41f }, { 0.27f, 0.27f, 0.29f }, { 0.38f, 0.35f, 0.35f },
    { 0.36f, 0.34f, 0.32f }, { 0.39f, 0.37f, 0.30f }, { 0.31f, 0.39f, 0.41f }, { 0.27f, 0.31f, 0.40f }, { 0.38f, 0.27f, 0.29f },
    { 0.21f, 0.44f, 0.14f }, { 0.20f, 0.13f, 0.08f }, { 0.88f, 0.88f, 0.87f }, { 0.29f, 0.29f, 0.32f }, { 0.34f, 0.24f, 0.15f },
    { 0.60f, 0.37f, 0.19f }, { 0.25f, 0.15f, 0.11f }, { 0.78f, 0.84f, 0.92f }, { 0.10f, 0.72f, 0.96f }, { 0.30f, 0.30f, 0.33f },
    { 0.30f, 0.30f, 0.33f }, { 0.30f, 0.30f, 0.33f },
};
static_assert(std::size(kTileColors) == Voxel::kAtlasColumns * Voxel::kAtlasRows);

constexpr std::size_t inventoryRows()
{
    return (Voxel::kCreativeBlocks.size() + kInventoryColumns - 1) / kInventoryColumns;
}

Color tileColor(Voxel::BlockTile tile)
{
    return kTileColors[static_cast<std::size_t>(tile)];
}

// The overlay writes linear colour, which an sRGB swapchain encodes; the table holds sRGB.
Color linear(Color srgb, float shade)
{
    return { std::pow(srgb.r * shade, 2.2f), std::pow(srgb.g * shade, 2.2f), std::pow(srgb.b * shade, 2.2f), 1.0f };
}

// A block seen from a corner: its top and the two sides in view, the sides darker the way the game shades faces.
void drawBlockIcon(OverlayCanvas& canvas, const HudRect& area, Voxel::BlockId id)
{
    const Voxel::BlockDefinition& block = Voxel::blockDefinition(id);
    const float size = std::min(area.width, area.height);
    const float centerX = area.x + area.width * 0.5f;
    const float top = area.y + (area.height - size) * 0.5f + size * 0.03f;
    const float halfWidth = size * 0.46f;
    const float quarter = size * 0.23f;  // Half the height of the top face.
    const float wall = size * 0.46f;     // Height of the sides.
    const float rim = top + quarter;     // Where the top face meets the sides at left and right.
    const float front = top + 2.0f * quarter;

    canvas.quad({ { { centerX, top }, { centerX + halfWidth, rim }, { centerX, front }, { centerX - halfWidth, rim } } },
                linear(tileColor(block.top), 1.0f));
    canvas.quad({ { { centerX - halfWidth, rim }, { centerX, front }, { centerX, front + wall }, { centerX - halfWidth, rim + wall } } },
                linear(tileColor(block.side), 0.78f));
    canvas.quad({ { { centerX, front }, { centerX + halfWidth, rim }, { centerX + halfWidth, rim + wall }, { centerX, front + wall } } },
                linear(tileColor(block.side), 0.58f));
}

void centeredText(OverlayCanvas& canvas, float scale, float centerX, float y, const std::string& text, Color color)
{
    const float textScale = kTextScale * scale;
    const float width = (static_cast<float>(text.size()) * kGlyphAdvance - 1.0f) * textScale;
    const float x = std::floor(centerX - width * 0.5f);
    canvas.text(x + textScale * 0.5f, y + textScale * 0.5f, text, textScale, kShade);
    canvas.text(x, y, text, textScale, color);
}

std::string displayName(Voxel::BlockId id)
{
    std::string name{ Voxel::blockDefinition(id).name };
    std::replace(name.begin(), name.end(), '_', ' ');
    return name;
}

void drawCrosshair(OverlayCanvas& canvas, float scale, float x, float y)
{
    const float arm = 10.0f * scale;
    const float thick = 2.0f * scale;
    canvas.rect(x - arm, y - thick, 2.0f * arm, 2.0f * thick, kShade);
    canvas.rect(x - thick, y - arm, 2.0f * thick, 2.0f * arm, kShade);
    canvas.rect(x - arm + scale, y - scale, 2.0f * (arm - scale), 2.0f * scale, kSelected);
    canvas.rect(x - scale, y - arm + scale, 2.0f * scale, 2.0f * (arm - scale), kSelected);
}

void drawHotbar(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    for (std::size_t i = 0; i < kHotbarSlots; ++i) {
        const HudRect slot = hotbarSlotRect(i, width, height);
        if (i == hud.selected)
            canvas.rect(slot.x - kBorder * scale, slot.y - kBorder * scale, slot.width + 2.0f * kBorder * scale,
                        slot.height + 2.0f * kBorder * scale, kSelected);
        canvas.rect(slot.x, slot.y, slot.width, slot.height, kSlot);
        const float inset = kIconInset * scale;
        drawBlockIcon(canvas, { slot.x + inset, slot.y + inset, slot.width - 2.0f * inset, slot.height - 2.0f * inset }, hud.hotbar[i]);
        canvas.text(slot.x + 3.0f * scale, slot.y + 3.0f * scale, std::to_string(i + 1), kSmallTextScale * scale, kText);
    }
}

void drawBrandMark(OverlayCanvas& canvas, float scale)
{
    const float x = 12.0f * scale;
    const float y = 12.0f * scale;
    const float width = 196.0f * scale;
    const float height = 38.0f * scale;
    canvas.rect(x, y, width, height, kPanel);
    canvas.rect(x, y, 3.0f * scale, height, kPanelEdge);
    canvas.text(x + 12.0f * scale, y + 5.0f * scale, "ARKVION", 2.0f * scale, kSelected);
    canvas.text(x + 84.0f * scale, y + 9.0f * scale, "A UNIVERSE WITHOUT LIMITS", 0.72f * scale, kPanelEdge);
}

void drawInventory(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    canvas.rect(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), kDim);

    const HudRect panel = inventoryPanelRect(width, height);
    const float edge = 2.0f * scale;
    canvas.rect(panel.x - edge, panel.y - edge, panel.width + 2.0f * edge, panel.height + 2.0f * edge, kPanelEdge);
    canvas.rect(panel.x, panel.y, panel.width, panel.height, kPanel);
    canvas.text(panel.x + kInventoryPadding * scale, panel.y + 10.0f * scale, "ARKVION  /  CREATIVE INVENTORY", kTextScale * scale, kText);

    const std::optional<std::size_t> hovered = inventorySlotAt(hud.cursorX, hud.cursorY, width, height);
    for (std::size_t i = 0; i < Voxel::kCreativeBlocks.size(); ++i) {
        const HudRect slot = inventorySlotRect(i, width, height);
        canvas.rect(slot.x, slot.y, slot.width, slot.height, kSlot);
        const float inset = 4.0f * scale;
        drawBlockIcon(canvas, { slot.x + inset, slot.y + inset, slot.width - 2.0f * inset, slot.height - 2.0f * inset },
                      Voxel::kCreativeBlocks[i]);
        if (Voxel::kCreativeBlocks[i] == hud.hotbar[hud.selected])
            canvas.rect(slot.x, slot.y, slot.width, scale, kSelected);  // Marks the block in the selected slot.
        if (hovered == i)
            canvas.rect(slot.x, slot.y, slot.width, slot.height, kHover);
    }

    const float footerY = panel.y + panel.height - (kInventoryFooter - 8.0f) * scale;
    const std::string hint = hovered ? displayName(Voxel::kCreativeBlocks[*hovered]) : "CLICK A BLOCK TO PUT IT IN THE SELECTED SLOT";
    canvas.text(panel.x + kInventoryPadding * scale, footerY - 4.0f * scale, hint, kTextScale * scale * (hovered ? 1.0f : 0.75f), kText);
}

}  // namespace

float hudScale(std::uint32_t height) noexcept
{
    return std::max(1.0f, std::floor(static_cast<float>(height) / 540.0f));
}

HudRect hotbarSlotRect(std::size_t index, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float size = kSlotSize * scale;
    const float gap = kSlotGap * scale;
    const float barWidth = static_cast<float>(kHotbarSlots) * size + static_cast<float>(kHotbarSlots - 1) * gap;
    const float left = std::floor(static_cast<float>(width) * 0.5f - barWidth * 0.5f);
    return { left + static_cast<float>(index) * (size + gap), static_cast<float>(height) - size - kBottomMargin * scale, size, size };
}

HudRect inventoryPanelRect(std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float slots = kInventorySlotSize * scale;
    const float gap = kSlotGap * scale;
    const float columns = static_cast<float>(kInventoryColumns);
    const float rows = static_cast<float>(inventoryRows());
    const float panelWidth = columns * slots + (columns - 1.0f) * gap + 2.0f * kInventoryPadding * scale;
    const float panelHeight = rows * slots + (rows - 1.0f) * gap + (kInventoryHeader + kInventoryFooter + kInventoryPadding) * scale;
    // Above the hotbar, centred on the screen.
    const HudRect hotbar = hotbarSlotRect(0, width, height);
    const float availableHeight = hotbar.y - 2.0f * kBorder * scale;
    return { std::floor((static_cast<float>(width) - panelWidth) * 0.5f),
             std::max(0.0f, std::floor((availableHeight - panelHeight) * 0.5f)), panelWidth, panelHeight };
}

HudRect inventorySlotRect(std::size_t index, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float slots = kInventorySlotSize * scale;
    const float gap = kSlotGap * scale;
    const HudRect panel = inventoryPanelRect(width, height);
    const float column = static_cast<float>(index % kInventoryColumns);
    const float row = static_cast<float>(index / kInventoryColumns);
    return { panel.x + kInventoryPadding * scale + column * (slots + gap), panel.y + kInventoryHeader * scale + row * (slots + gap), slots,
             slots };
}

std::optional<std::size_t> hotbarSlotAt(float x, float y, std::uint32_t width, std::uint32_t height)
{
    for (std::size_t i = 0; i < kHotbarSlots; ++i)
        if (hotbarSlotRect(i, width, height).contains(x, y))
            return i;
    return std::nullopt;
}

std::optional<std::size_t> inventorySlotAt(float x, float y, std::uint32_t width, std::uint32_t height)
{
    for (std::size_t i = 0; i < Voxel::kCreativeBlocks.size(); ++i)
        if (inventorySlotRect(i, width, height).contains(x, y))
            return i;
    return std::nullopt;
}

void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float centerX = std::floor(static_cast<float>(width) * 0.5f);
    drawBrandMark(canvas, scale);
    if (hud.inventoryOpen)
        drawInventory(canvas, hud, width, height);
    else
        drawCrosshair(canvas, scale, centerX, std::floor(static_cast<float>(height) * 0.5f));

    drawHotbar(canvas, hud, width, height);
    if (hud.loading)
        centeredText(canvas, scale, centerX, std::floor(static_cast<float>(height) * 0.3f), "LOADING TERRAIN", kText);
    if (!hud.inventoryOpen) {
        const HudRect first = hotbarSlotRect(0, width, height);
        centeredText(canvas, scale, centerX, first.y - 22.0f * scale, displayName(hud.hotbar[hud.selected]), kText);
        if (hud.saveFailed)
            centeredText(canvas, scale, centerX, first.y - 44.0f * scale, "COULD NOT SAVE THE WORLD", kAlert);
    } else if (hud.saveFailed) {
        centeredText(canvas, scale, centerX, 12.0f * scale, "COULD NOT SAVE THE WORLD", kAlert);
    }
}

}  // namespace Engine::Render

#include "Hud.hpp"

#include "engine/voxel/Blocks.hpp"
#include "engine/voxel/Materials.hpp"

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

constexpr float kSlotSize = 48.0f;
constexpr float kSlotGap = 4.0f;
constexpr float kIconInset = 6.0f;
constexpr float kBorder = 3.0f;
constexpr float kBottomMargin = 14.0f;
constexpr float kTextScale = 2.0f;
constexpr float kSmallTextScale = 1.0f;
constexpr float kGlyphAdvance = 6.0f;

constexpr std::size_t kMinInventoryColumns = 12;
constexpr std::size_t kMaxInventoryColumns = 24;
constexpr float kInventorySlotSize = 44.0f;
constexpr float kInventoryPadding = 16.0f;
constexpr float kInventoryHeader = 30.0f;
constexpr float kInventoryTabBar = 28.0f;
constexpr float kInventoryFooter = 30.0f;
constexpr float kTabTextScale = 1.5f;

constexpr std::size_t largestTab()
{
    std::size_t largest = 0;
    for (const Voxel::CreativeTab& tab : Voxel::kCreativeTabs)
        largest = std::max(largest, tab.count);
    return largest;
}

constexpr std::size_t inventoryRowsFor(std::size_t columns)
{
    return (largestTab() + columns - 1) / columns;
}

constexpr int kIconCells = 4;
constexpr int kPlantIconSize = 8;

Color linear(Voxel::Rgb srgb, float shade)
{
    return { std::pow(srgb.r * shade, 2.2f), std::pow(srgb.g * shade, 2.2f), std::pow(srgb.b * shade, 2.2f), 1.0f };
}

Point lerp(Point origin, Point u, Point v, float s, float t)
{
    return { origin.x + u.x * s + v.x * t, origin.y + u.y * s + v.y * t };
}

void drawFaceCells(OverlayCanvas& canvas, Point origin, Point u, Point v, Voxel::BlockTile tile, bool top, float shade)
{
    constexpr float step = 1.0f / static_cast<float>(kIconCells);
    for (int j = 0; j < kIconCells; ++j) {
        for (int i = 0; i < kIconCells; ++i) {
            const float s0 = static_cast<float>(i) * step;
            const float t0 = static_cast<float>(j) * step;
            canvas.quad({ lerp(origin, u, v, s0, t0), lerp(origin, u, v, s0 + step, t0), lerp(origin, u, v, s0 + step, t0 + step),
                          lerp(origin, u, v, s0, t0 + step) },
                        linear(Voxel::iconCell(tile, top, i, j, kIconCells), shade));
        }
    }
}

void drawPlantIcon(OverlayCanvas& canvas, const HudRect& area, Voxel::BlockTile tile)
{
    const Voxel::PlantSprite& sprite = Voxel::plantSprite(tile);
    const float size = std::min(area.width, area.height);
    const float cell = size / static_cast<float>(kPlantIconSize);
    const float left = area.x + (area.width - size) * 0.5f;
    const float bottom = area.y + (area.height + size) * 0.5f;
    constexpr int stride = Voxel::kSpriteSize / kPlantIconSize;
    for (int y = 0; y < kPlantIconSize; ++y) {
        for (int x = 0; x < kPlantIconSize; ++x) {
            std::uint8_t value = 0;
            for (int dy = 0; dy < stride && value == 0; ++dy) {
                for (int dx = 0; dx < stride && value == 0; ++dx)
                    value = sprite.at(x * stride + dx, y * stride + dy);
            }
            if (value == 0)
                continue;
            const float shade = 0.7f + 0.3f * static_cast<float>(y) / static_cast<float>(kPlantIconSize - 1);
            canvas.rect(left + static_cast<float>(x) * cell, bottom - static_cast<float>(y + 1) * cell, cell, cell,
                        linear(Voxel::plantIconColor(tile, value), shade));
        }
    }
}

struct IconGeometry {
    float centerX = 0.0f;
    float top = 0.0f;
    float halfWidth = 0.0f;
    float quarter = 0.0f;
    float wall = 0.0f;
};

void drawBoxIcon(OverlayCanvas& canvas,
                 const IconGeometry& g,
                 const Voxel::BlockDefinition& block,
                 float depthShare,
                 float height,
                 float lift)
{
    const float apex = g.top + lift;
    const float wall = g.wall * height;
    const Point u{ g.halfWidth, g.quarter };
    const Point v{ -g.halfWidth * depthShare, g.quarter * depthShare };
    const float rim = apex + g.quarter * depthShare;
    const float far = apex + 2.0f * g.quarter * depthShare;
    drawFaceCells(canvas, { g.centerX, apex }, u, v, block.top, true, 1.0f);
    drawFaceCells(canvas, { g.centerX - g.halfWidth * depthShare, rim }, u, { 0.0f, wall }, block.side, false, 0.78f);
    drawFaceCells(canvas, { g.centerX + g.halfWidth * (1.0f - depthShare), far }, { g.halfWidth * depthShare, -g.quarter * depthShare },
                  { 0.0f, wall }, block.side, false, 0.58f);
}

bool flatIconCell(Voxel::BlockShape shape, int x, int y)
{
    switch (shape) {
        case Voxel::BlockShape::Fence:
            return x == 1 || x == 2 || x == 5 || x == 6 || ((y == 2 || y == 3 || y == 5 || y == 6) && x >= 3 && x <= 4);
        case Voxel::BlockShape::Gate:
            return x <= 1 || x >= 6 || (y >= 2 && y <= 3) || (y >= 5 && y <= 6);
        case Voxel::BlockShape::Wall:
            return x >= 1 && x <= 6 && y >= 1;
        case Voxel::BlockShape::Door:
            return x >= 2 && x <= 5;
        case Voxel::BlockShape::Ladder:
            return x >= 1 && x <= 6;
        case Voxel::BlockShape::Torch:
            return x >= 3 && x <= 4 && y >= 1;
        case Voxel::BlockShape::Lantern:
            return (x >= 2 && x <= 5 && y >= 2 && y <= 6) || (x >= 3 && x <= 4 && (y == 1 || y == 7));
        case Voxel::BlockShape::Sign:
            return x >= 0 && y >= 2 && y <= 4;
        case Voxel::BlockShape::Banner:
            return (y == 0) || (x >= 1 && x <= 6 && y >= 1);
        default:
            return true;
    }
}

void drawFlatIcon(OverlayCanvas& canvas, const HudRect& area, const Voxel::BlockDefinition& block)
{
    constexpr int cells = 8;
    const float size = std::min(area.width, area.height) * 0.92f;
    const float cell = size / static_cast<float>(cells);
    const float left = area.x + (area.width - size) * 0.5f;
    const float top = area.y + (area.height - size) * 0.5f;
    const Voxel::BlockTile tile = block.side;
    for (int y = 0; y < cells; ++y) {
        for (int x = 0; x < cells; ++x) {
            if (!flatIconCell(block.shape, x, y))
                continue;
            const float shade = block.shape == Voxel::BlockShape::Torch ? 1.0f : 0.92f;
            canvas.rect(left + static_cast<float>(x) * cell, top + static_cast<float>(y) * cell, cell, cell,
                        linear(Voxel::iconCell(tile, false, x, y, cells), shade));
        }
    }
}

void drawBlockIcon(OverlayCanvas& canvas, const HudRect& area, Voxel::BlockId id)
{
    const Voxel::BlockDefinition& block = Voxel::blockDefinition(id);
    if (block.plant) {
        drawPlantIcon(canvas, area, block.top);
        return;
    }
    switch (block.shape) {
        case Voxel::BlockShape::Fence:
        case Voxel::BlockShape::Gate:
        case Voxel::BlockShape::Wall:
        case Voxel::BlockShape::Door:
        case Voxel::BlockShape::Ladder:
        case Voxel::BlockShape::Torch:
        case Voxel::BlockShape::Lantern:
        case Voxel::BlockShape::Sign:
        case Voxel::BlockShape::Banner:
            drawFlatIcon(canvas, area, block);
            return;
        case Voxel::BlockShape::Pane:
            drawFlatIcon(canvas, area, block);
            return;
        default:
            break;
    }
    const float size = std::min(area.width, area.height);
    IconGeometry g;
    g.centerX = area.x + area.width * 0.5f;
    g.top = area.y + (area.height - size) * 0.5f + size * 0.03f;
    g.halfWidth = size * 0.46f;
    g.quarter = size * 0.23f;
    g.wall = size * 0.46f;
    if (block.shape == Voxel::BlockShape::Slab) {
        drawBoxIcon(canvas, g, block, 1.0f, 0.5f, g.wall * (block.state == 0 ? 0.5f : 0.0f));
    } else if (block.shape == Voxel::BlockShape::Stairs) {
        drawBoxIcon(canvas, g, block, 1.0f, 0.5f, g.wall * 0.5f);
        drawBoxIcon(canvas, g, block, 0.5f, 0.5f, 0.0f);
    } else if (block.shape == Voxel::BlockShape::Trapdoor) {
        drawBoxIcon(canvas, g, block, 1.0f, 0.1875f, g.wall * 0.8125f);
    } else if (block.shape == Voxel::BlockShape::Carpet) {
        drawBoxIcon(canvas, g, block, 1.0f, 0.0625f, g.wall * 0.9375f);
    } else if (block.shape == Voxel::BlockShape::Chest) {
        drawBoxIcon(canvas, g, block, 0.875f, 0.875f, g.wall * 0.125f);
    } else if (block.shape == Voxel::BlockShape::Beam) {
        drawBoxIcon(canvas, g, block, 1.0f, 0.375f, g.wall * 0.3125f);
    } else {
        drawBoxIcon(canvas, g, block, 1.0f, 1.0f, 0.0f);
    }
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

void drawInventory(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    canvas.rect(0.0f, 0.0f, static_cast<float>(width), static_cast<float>(height), kDim);

    const HudRect panel = inventoryPanelRect(width, height);
    const float edge = 2.0f * scale;
    canvas.rect(panel.x - edge, panel.y - edge, panel.width + 2.0f * edge, panel.height + 2.0f * edge, kPanelEdge);
    canvas.rect(panel.x, panel.y, panel.width, panel.height, kPanel);
    canvas.text(panel.x + kInventoryPadding * scale, panel.y + 10.0f * scale, "INVENTORY", kTextScale * scale, kText);

    const std::size_t activeTab = std::min(hud.inventoryTab, Voxel::kCreativeTabs.size() - 1);
    const std::optional<std::size_t> hoveredTab = inventoryTabAt(hud.cursorX, hud.cursorY, width, height);
    for (std::size_t tab = 0; tab < Voxel::kCreativeTabs.size(); ++tab) {
        const HudRect rect = inventoryTabRect(tab, width, height);
        canvas.rect(rect.x, rect.y, rect.width, rect.height, tab == activeTab ? kPanelEdge : kSlot);
        if (hoveredTab == tab && tab != activeTab)
            canvas.rect(rect.x, rect.y, rect.width, rect.height, kHover);
        const std::string name{ Voxel::kCreativeTabs[tab].name };
        const float textScale = kTabTextScale * scale;
        const float textWidth = (static_cast<float>(name.size()) * kGlyphAdvance - 1.0f) * textScale;
        canvas.text(std::floor(rect.x + (rect.width - textWidth) * 0.5f), std::floor(rect.y + (rect.height - 7.0f * textScale) * 0.5f),
                    name, textScale, kText);
    }

    const Voxel::CreativeTab& tab = Voxel::kCreativeTabs[activeTab];
    const std::optional<std::size_t> hovered = inventorySlotAt(hud.cursorX, hud.cursorY, width, height, activeTab);
    for (std::size_t i = 0; i < tab.count; ++i) {
        const HudRect slot = inventorySlotRect(i, width, height);
        const Voxel::BlockId id = Voxel::kCreativeBlocks[tab.first + i];
        canvas.rect(slot.x, slot.y, slot.width, slot.height, kSlot);
        const float inset = 4.0f * scale;
        drawBlockIcon(canvas, { slot.x + inset, slot.y + inset, slot.width - 2.0f * inset, slot.height - 2.0f * inset }, id);
        if (id == hud.hotbar[hud.selected])
            canvas.rect(slot.x, slot.y, slot.width, scale, kSelected);
        if (hovered == tab.first + i)
            canvas.rect(slot.x, slot.y, slot.width, slot.height, kHover);
    }

    const float footerY = panel.y + panel.height - (kInventoryFooter - 8.0f) * scale;
    const std::string hint = hovered ? displayName(Voxel::kCreativeBlocks[*hovered]) : "CLICK A BLOCK TO PUT IT IN THE SELECTED SLOT";
    canvas.text(panel.x + kInventoryPadding * scale, footerY - 4.0f * scale, hint, kTextScale * scale * (hovered ? 1.0f : 0.75f), kText);
}
}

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

namespace {
std::size_t inventoryColumns(std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float slots = kInventorySlotSize * scale;
    const float gap = kSlotGap * scale;
    const float chrome = (kInventoryHeader + kInventoryTabBar + kInventoryFooter + kInventoryPadding) * scale;
    const float availableHeight = hotbarSlotRect(0, width, height).y - 2.0f * kBorder * scale;
    std::size_t columns = kMinInventoryColumns;
    while (columns < kMaxInventoryColumns) {
        const float rows = static_cast<float>(inventoryRowsFor(columns));
        const float panelHeight = rows * slots + (rows - 1.0f) * gap + chrome;
        const float nextWidth =
            static_cast<float>(columns + 1) * slots + static_cast<float>(columns) * gap + 2.0f * kInventoryPadding * scale;
        if (panelHeight <= availableHeight || nextWidth > static_cast<float>(width))
            break;
        ++columns;
    }
    return columns;
}
}

HudRect inventoryPanelRect(std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float slots = kInventorySlotSize * scale;
    const float gap = kSlotGap * scale;
    const std::size_t columnCount = inventoryColumns(width, height);
    const float columns = static_cast<float>(columnCount);
    const float rows = static_cast<float>(inventoryRowsFor(columnCount));
    const float panelWidth = columns * slots + (columns - 1.0f) * gap + 2.0f * kInventoryPadding * scale;
    const float panelHeight =
        rows * slots + (rows - 1.0f) * gap + (kInventoryHeader + kInventoryTabBar + kInventoryFooter + kInventoryPadding) * scale;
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
    const std::size_t columns = inventoryColumns(width, height);
    const float column = static_cast<float>(index % columns);
    const float row = static_cast<float>(index / columns);
    return { panel.x + kInventoryPadding * scale + column * (slots + gap),
             panel.y + (kInventoryHeader + kInventoryTabBar) * scale + row * (slots + gap), slots, slots };
}

HudRect inventoryTabRect(std::size_t tab, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const HudRect panel = inventoryPanelRect(width, height);
    const float count = static_cast<float>(Voxel::kCreativeTabs.size());
    const float gap = 2.0f * scale;
    const float inner = panel.width - 2.0f * kInventoryPadding * scale;
    const float tabWidth = (inner - (count - 1.0f) * gap) / count;
    return { panel.x + kInventoryPadding * scale + static_cast<float>(tab) * (tabWidth + gap), panel.y + kInventoryHeader * scale, tabWidth,
             (kInventoryTabBar - 6.0f) * scale };
}

std::optional<std::size_t> inventoryTabAt(float x, float y, std::uint32_t width, std::uint32_t height)
{
    for (std::size_t tab = 0; tab < Voxel::kCreativeTabs.size(); ++tab)
        if (inventoryTabRect(tab, width, height).contains(x, y))
            return tab;
    return std::nullopt;
}

std::optional<std::size_t> hotbarSlotAt(float x, float y, std::uint32_t width, std::uint32_t height)
{
    for (std::size_t i = 0; i < kHotbarSlots; ++i)
        if (hotbarSlotRect(i, width, height).contains(x, y))
            return i;
    return std::nullopt;
}

std::optional<std::size_t> inventorySlotAt(float x, float y, std::uint32_t width, std::uint32_t height, std::size_t tab)
{
    const Voxel::CreativeTab& page = Voxel::kCreativeTabs[std::min(tab, Voxel::kCreativeTabs.size() - 1)];
    for (std::size_t i = 0; i < page.count; ++i)
        if (inventorySlotRect(i, width, height).contains(x, y))
            return page.first + i;
    return std::nullopt;
}

void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float scale = hudScale(height);
    const float centerX = std::floor(static_cast<float>(width) * 0.5f);
    if (hud.inventoryOpen)
        drawInventory(canvas, hud, width, height);
    else
        drawCrosshair(canvas, scale, centerX, std::floor(static_cast<float>(height) * 0.5f));

    drawHotbar(canvas, hud, width, height);
    if (hud.loading)
        centeredText(canvas, scale, centerX, std::floor(static_cast<float>(height) * 0.3f), "LOADING TERRAIN", kText);
    else if (hud.showHint && !hud.inventoryOpen)
        centeredText(canvas, scale, centerX, 12.0f * scale, "E  CHOOSE BLOCKS      F3  CONTROLS AND INFO", kText);
    if (!hud.inventoryOpen) {
        const HudRect first = hotbarSlotRect(0, width, height);
        centeredText(canvas, scale, centerX, first.y - 22.0f * scale, displayName(hud.hotbar[hud.selected]), kText);
        if (hud.saveFailed)
            centeredText(canvas, scale, centerX, first.y - 44.0f * scale, "COULD NOT SAVE THE WORLD", kAlert);
    } else if (hud.saveFailed) {
        centeredText(canvas, scale, centerX, 12.0f * scale, "COULD NOT SAVE THE WORLD", kAlert);
    }
}
}

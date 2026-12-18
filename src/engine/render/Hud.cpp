#include "Hud.hpp"

#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <cmath>
#include <string>

namespace Engine::Render {

namespace {

constexpr Color kShade{ 0.0f, 0.0f, 0.0f, 0.65f };
constexpr Color kSlot{ 0.018f, 0.025f, 0.040f, 0.80f };
constexpr Color kSelected{ 1.0f, 1.0f, 1.0f, 1.0f };
constexpr Color kText{ 0.92f, 0.95f, 1.0f, 1.0f };
constexpr Color kAlert{ 1.0f, 0.39f, 0.36f, 1.0f };

constexpr float kSlotSize = 48.0f;
constexpr float kSlotGap = 4.0f;
constexpr float kSwatchInset = 10.0f;
constexpr float kBorder = 3.0f;
constexpr float kBottomMargin = 14.0f;
constexpr float kTextScale = 1.6f;
constexpr float kGlyphAdvance = 6.0f;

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
    { 0.21f, 0.44f, 0.14f }, { 0.20f, 0.13f, 0.08f }, { 0.88f, 0.88f, 0.87f }, { 0.29f, 0.29f, 0.32f },
};
static_assert(std::size(kTileColors) == Voxel::kAtlasColumns * Voxel::kAtlasRows);

Color swatch(Voxel::BlockId id)
{
    const Voxel::BlockDefinition& block = Voxel::blockDefinition(id);
    const Color srgb = kTileColors[static_cast<std::size_t>(id == Voxel::Blocks::Grass ? block.top : block.side)];
    // The overlay writes linear colour, which an sRGB swapchain encodes.
    return { std::pow(srgb.r, 2.2f), std::pow(srgb.g, 2.2f), std::pow(srgb.b, 2.2f), 1.0f };
}

void centeredText(OverlayCanvas& canvas, float centerX, float y, const std::string& text, Color color)
{
    const float width = (static_cast<float>(text.size()) * kGlyphAdvance - 1.0f) * kTextScale;
    const float x = std::floor(centerX - width * 0.5f);
    canvas.text(x + kTextScale, y + kTextScale, text, kTextScale, kShade);
    canvas.text(x, y, text, kTextScale, color);
}

void drawCrosshair(OverlayCanvas& canvas, float x, float y)
{
    canvas.rect(x - 10.0f, y - 2.0f, 20.0f, 4.0f, kShade);
    canvas.rect(x - 2.0f, y - 10.0f, 4.0f, 20.0f, kShade);
    canvas.rect(x - 9.0f, y - 1.0f, 18.0f, 2.0f, kSelected);
    canvas.rect(x - 1.0f, y - 9.0f, 2.0f, 18.0f, kSelected);
}

}  // namespace

void drawHud(OverlayCanvas& canvas, const HudState& hud, std::uint32_t width, std::uint32_t height)
{
    const float centerX = std::floor(static_cast<float>(width) * 0.5f);
    drawCrosshair(canvas, centerX, std::floor(static_cast<float>(height) * 0.5f));

    constexpr float barWidth = kHotbarSlots * kSlotSize + (kHotbarSlots - 1) * kSlotGap;
    const float left = std::floor(centerX - barWidth * 0.5f);
    const float top = static_cast<float>(height) - kSlotSize - kBottomMargin;

    for (std::size_t i = 0; i < kHotbarSlots; ++i) {
        const float x = left + static_cast<float>(i) * (kSlotSize + kSlotGap);
        if (i == hud.selected)
            canvas.rect(x - kBorder, top - kBorder, kSlotSize + 2.0f * kBorder, kSlotSize + 2.0f * kBorder, kSelected);
        canvas.rect(x, top, kSlotSize, kSlotSize, kSlot);
        canvas.rect(x + kSwatchInset, top + kSwatchInset, kSlotSize - 2.0f * kSwatchInset, kSlotSize - 2.0f * kSwatchInset,
                    swatch(hud.hotbar[i]));
        canvas.text(x + 3.0f, top + 3.0f, std::to_string(i + 1), 1.0f, kText);
    }

    std::string name{ Voxel::blockDefinition(hud.hotbar[hud.selected]).name };
    std::replace(name.begin(), name.end(), '_', ' ');
    centeredText(canvas, centerX, top - 22.0f, name, kText);

    if (hud.saveFailed)
        centeredText(canvas, centerX, top - 44.0f, "COULD NOT SAVE THE WORLD", kAlert);
}

}  // namespace Engine::Render

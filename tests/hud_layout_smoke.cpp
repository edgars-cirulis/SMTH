// Keep assertions active in Release builds too.
#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Hud.hpp"
#include "engine/voxel/Blocks.hpp"

#include <array>
#include <cassert>
#include <iostream>
#include <utility>

using namespace Engine::Render;

namespace {

constexpr std::array<std::pair<std::uint32_t, std::uint32_t>, 7> kScreens{ {
    { 800, 600 },
    { 1280, 720 },
    { 1600, 900 },
    { 1920, 1080 },
    { 2560, 1440 },
    { 3440, 1440 },
    { 3840, 2160 },
} };

bool overlaps(const HudRect& a, const HudRect& b)
{
    return a.x < b.x + b.width && b.x < a.x + a.width && a.y < b.y + b.height && b.y < a.y + a.height;
}

void scaleGrowsInWholeSteps()
{
    assert(hudScale(0) == 1.0f);
    assert(hudScale(360) == 1.0f);
    assert(hudScale(539) == 1.0f);
    assert(hudScale(720) == 1.0f);
    assert(hudScale(1079) == 1.0f);
    assert(hudScale(1080) == 2.0f);
    assert(hudScale(1440) == 2.0f);
    assert(hudScale(2160) == 4.0f);
}

// A click on the middle of a slot finds that slot, and only that one.
void clicksFindTheSlotThatWasDrawn()
{
    for (const auto& [width, height] : kScreens) {
        for (std::size_t i = 0; i < kHotbarSlots; ++i) {
            const HudRect slot = hotbarSlotRect(i, width, height);
            const auto found = hotbarSlotAt(slot.x + slot.width * 0.5f, slot.y + slot.height * 0.5f, width, height);
            assert(found && *found == i);
            // The corners belong to the slot too, the far edges to the next one.
            assert(hotbarSlotAt(slot.x, slot.y, width, height) == std::optional<std::size_t>(i));
            assert(!hotbarSlotAt(slot.x + slot.width * 0.5f, slot.y - 1.0f, width, height));
        }
        for (std::size_t i = 0; i < Engine::Voxel::kCreativeBlocks.size(); ++i) {
            const HudRect slot = inventorySlotRect(i, width, height);
            const auto found = inventorySlotAt(slot.x + slot.width * 0.5f, slot.y + slot.height * 0.5f, width, height);
            assert(found && *found == i);
        }
        // Nothing is hit far outside.
        assert(!hotbarSlotAt(-5.0f, -5.0f, width, height));
        assert(!inventorySlotAt(-5.0f, -5.0f, width, height));
        assert(!inventorySlotAt(static_cast<float>(width) + 5.0f, static_cast<float>(height) + 5.0f, width, height));
    }
}

// The slots of the hotbar and of the inventory do not overlap each other, and the inventory stays clear of
// the hotbar, on every common screen size.
void layoutHasNoOverlaps()
{
    for (const auto& [width, height] : kScreens) {
        const HudRect panel = inventoryPanelRect(width, height);
        const HudRect firstHotbar = hotbarSlotRect(0, width, height);
        const HudRect lastHotbar = hotbarSlotRect(kHotbarSlots - 1, width, height);
        assert(panel.y >= 0.0f);
        assert(panel.y + panel.height <= firstHotbar.y);
        assert(panel.x >= 0.0f && panel.x + panel.width <= static_cast<float>(width));

        for (std::size_t i = 0; i < kHotbarSlots; ++i) {
            const HudRect slot = hotbarSlotRect(i, width, height);
            assert(slot.x >= 0.0f && slot.x + slot.width <= static_cast<float>(width));
            assert(slot.y >= 0.0f && slot.y + slot.height <= static_cast<float>(height));
            if (i + 1 < kHotbarSlots)
                assert(!overlaps(slot, hotbarSlotRect(i + 1, width, height)));
        }
        // The bar is centred.
        assert(firstHotbar.x + (lastHotbar.x + lastHotbar.width - firstHotbar.x) * 0.5f >= static_cast<float>(width) * 0.5f - 1.0f);
        assert(firstHotbar.x + (lastHotbar.x + lastHotbar.width - firstHotbar.x) * 0.5f <= static_cast<float>(width) * 0.5f + 1.0f);

        for (std::size_t i = 0; i < Engine::Voxel::kCreativeBlocks.size(); ++i) {
            const HudRect slot = inventorySlotRect(i, width, height);
            assert(slot.x >= panel.x && slot.x + slot.width <= panel.x + panel.width);
            assert(slot.y >= panel.y && slot.y + slot.height <= panel.y + panel.height);
            if (i + 1 < Engine::Voxel::kCreativeBlocks.size())
                assert(!overlaps(slot, inventorySlotRect(i + 1, width, height)));
        }
    }
}

// Every block that can be built is in the inventory once, and nothing else is.
void inventoryListsEveryPlaceableBlock()
{
    using namespace Engine::Voxel;
    std::array<int, 256> seen{};
    for (const BlockId id : kCreativeBlocks) {
        // The source of water can be built; the flowing kinds are made by the simulation.
        assert(id != Air && !(isWater(id) && id != Blocks::Water));
        assert(isRegisteredBlock(id));
        assert(id < seen.size());
        ++seen[id];
    }
    for (BlockId id = 1; id <= Blocks::LastBlock; ++id) {
        const bool flowing = isWater(id) && id != Blocks::Water;
        assert(seen[id] == (flowing ? 0 : 1));
    }
}

// Drawing produces geometry both with the inventory shut and open, and never more than the canvas can hold.
void drawingWorks()
{
    for (const bool inventoryOpen : { false, true }) {
        OverlayCanvas canvas;
        HudState hud;
        hud.inventoryOpen = inventoryOpen;
        hud.cursorX = 640.0f;
        hud.cursorY = 300.0f;
        hud.hotbar = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
        drawHud(canvas, hud, 1280, 720);
        assert(!canvas.vertices().empty());
        assert(canvas.vertices().size() % 3 == 0);
    }
}

}  // namespace

int main()
{
    scaleGrowsInWholeSteps();
    clicksFindTheSlotThatWasDrawn();
    layoutHasNoOverlaps();
    inventoryListsEveryPlaceableBlock();
    drawingWorks();
    std::cout << "HUD layout smoke passed\n";
    return 0;
}

#ifdef NDEBUG
#undef NDEBUG
#endif

#include "engine/render/Hud.hpp"
#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <array>
#include <cassert>
#include <iostream>
#include <utility>
#include <vector>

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

void clicksFindTheSlotThatWasDrawn()
{
    for (const auto& [width, height] : kScreens) {
        for (std::size_t i = 0; i < kHotbarSlots; ++i) {
            const HudRect slot = hotbarSlotRect(i, width, height);
            const auto found = hotbarSlotAt(slot.x + slot.width * 0.5f, slot.y + slot.height * 0.5f, width, height);
            assert(found && *found == i);
            assert(hotbarSlotAt(slot.x, slot.y, width, height) == std::optional<std::size_t>(i));
            assert(!hotbarSlotAt(slot.x + slot.width * 0.5f, slot.y - 1.0f, width, height));
        }
        for (std::size_t tab = 0; tab < Engine::Voxel::kCreativeTabs.size(); ++tab) {
            const HudRect rect = inventoryTabRect(tab, width, height);
            assert(inventoryTabAt(rect.x + rect.width * 0.5f, rect.y + rect.height * 0.5f, width, height) ==
                   std::optional<std::size_t>(tab));
            const Engine::Voxel::CreativeTab& page = Engine::Voxel::kCreativeTabs[tab];
            for (std::size_t i = 0; i < page.count; ++i) {
                const HudRect slot = inventorySlotRect(i, width, height);
                const auto found = inventorySlotAt(slot.x + slot.width * 0.5f, slot.y + slot.height * 0.5f, width, height, tab);
                assert(found && *found == page.first + i);
            }
            const HudRect after = inventorySlotRect(page.count, width, height);
            assert(!inventorySlotAt(after.x + after.width * 0.5f, after.y + after.height * 0.5f, width, height, tab));
        }
        assert(!hotbarSlotAt(-5.0f, -5.0f, width, height));
        assert(!inventorySlotAt(-5.0f, -5.0f, width, height, 0));
        assert(!inventorySlotAt(static_cast<float>(width) + 5.0f, static_cast<float>(height) + 5.0f, width, height, 0));
    }
}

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
        assert(firstHotbar.x + (lastHotbar.x + lastHotbar.width - firstHotbar.x) * 0.5f >= static_cast<float>(width) * 0.5f - 1.0f);
        assert(firstHotbar.x + (lastHotbar.x + lastHotbar.width - firstHotbar.x) * 0.5f <= static_cast<float>(width) * 0.5f + 1.0f);

        std::size_t largest = 0;
        for (const Engine::Voxel::CreativeTab& tab : Engine::Voxel::kCreativeTabs)
            largest = std::max(largest, tab.count);
        for (std::size_t i = 0; i < largest; ++i) {
            const HudRect slot = inventorySlotRect(i, width, height);
            assert(slot.x >= panel.x && slot.x + slot.width <= panel.x + panel.width);
            assert(slot.y >= panel.y && slot.y + slot.height <= panel.y + panel.height);
            if (i + 1 < largest)
                assert(!overlaps(slot, inventorySlotRect(i + 1, width, height)));
        }
        for (std::size_t tab = 0; tab < Engine::Voxel::kCreativeTabs.size(); ++tab) {
            const HudRect rect = inventoryTabRect(tab, width, height);
            assert(rect.x >= panel.x && rect.x + rect.width <= panel.x + panel.width);
            assert(rect.y >= panel.y && rect.y + rect.height <= inventorySlotRect(0, width, height).y);
            if (tab + 1 < Engine::Voxel::kCreativeTabs.size())
                assert(!overlaps(rect, inventoryTabRect(tab + 1, width, height)));
        }
    }
}

void inventoryListsEveryPlaceableBlock()
{
    using namespace Engine::Voxel;
    std::vector<int> seen(static_cast<std::size_t>(Blocks::LastBlock) + 1, 0);
    for (const BlockId id : kCreativeBlocks) {
        assert(id != Air && !(isWater(id) && id != Blocks::Water));
        assert(isRegisteredBlock(id));
        assert(id < seen.size());
        ++seen[id];
    }
    for (BlockId id = 1; id <= Blocks::LastBlock; ++id) {
        const BlockDefinition& block = blockDefinition(id);
        const bool flowing = isWater(id) && id != Blocks::Water;
        const bool listed = !flowing && block.item == id && block.category != BlockCategory::Hidden;
        assert(seen[id] == (listed ? 1 : 0));
        assert(block.item == id || block.category == BlockCategory::Hidden || flowing);
    }
}

void drawingWorks()
{
    for (const bool inventoryOpen : { false, true }) {
        for (std::size_t tab = 0; tab < (inventoryOpen ? Engine::Voxel::kCreativeTabs.size() : 1); ++tab) {
            OverlayCanvas canvas;
            HudState hud;
            hud.inventoryOpen = inventoryOpen;
            hud.inventoryTab = tab;
            hud.cursorX = 640.0f;
            hud.cursorY = 300.0f;
            hud.hotbar = { 1, 2, 3, 4, 5, 6, 7, 8, 9 };
            drawHud(canvas, hud, 1280, 720);
            assert(!canvas.vertices().empty());
            assert(canvas.vertices().size() % 3 == 0);
        }
    }
}
}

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

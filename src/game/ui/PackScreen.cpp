#include "PackScreen.hpp"

#include "GameHud.hpp"
#include "engine/render/AvatarModel.hpp"
#include "engine/voxel/BlockPlacement.hpp"

#include <algorithm>
#include <cctype>
#include <cmath>

namespace Game {
namespace {
using Engine::Render::colorOf;
using Engine::Render::faded;

constexpr float kSlot = 46.0f;
constexpr float kPitch = 50.0f;
constexpr std::array<std::string_view, kRecipePages> kPageNames{ "Tools", "Basics", "Building", "Colors" };

Area slotAt(const Ui& ui, float x, float y, std::size_t column, std::size_t row)
{
    return { x + ui.px(kPitch * static_cast<float>(column)), y + ui.px(kPitch * static_cast<float>(row)), ui.px(kSlot), ui.px(kSlot) };
}

bool contains(std::string_view name, std::string_view wanted)
{
    const auto same = [](char a, char b) {
        return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
    };
    return wanted.empty() || std::search(name.begin(), name.end(), wanted.begin(), wanted.end(), same) != name.end();
}

std::optional<std::size_t> numberKey(const Ui& ui)
{
    if (ui.editing())
        return std::nullopt;
    for (const char32_t code : ui.input().typed)
        if (code >= U'1' && code <= U'9')
            return static_cast<std::size_t>(code - U'1');
    return std::nullopt;
}

void moveInto(std::span<ItemStack> slots, ItemStack& stack)
{
    for (ItemStack& slot : slots)
        if (!slot.empty())
            mergeInto(slot, stack);
    for (ItemStack& slot : slots)
        if (slot.empty())
            mergeInto(slot, stack);
    if (stack.count == 0)
        stack = {};
}
}

void PackScreen::open(const OpenStation& wanted)
{
    station = wanted;
    offset = 0;
    search.clear();
}

void PackScreen::close(Session& session)
{
    const auto giveBack = [&session](ItemStack& stack) {
        if (stack.empty())
            return;
        stack.count = static_cast<std::uint8_t>(stack.count - session.inventory.add(stack));
        if (stack.count > 0)
            session.throwOut(stack);
        stack = {};
    };
    giveBack(held);
    for (ItemStack& stack : grid)
        giveBack(stack);
    station = {};
}

void PackScreen::update(Ui& ui, Session& session)
{
    if (!session.stationInReach(station)) {
        close(session);
        return;
    }
    ui.dim(0.55f);
    if (session.creative() && station.kind == Station::Pack)
        creative(ui, session);
    else
        survival(ui, session);
    if (!held.empty()) {
        const float size = ui.px(44);
        const Area area{ ui.input().x - 0.5f * size, ui.input().y - 0.5f * size, size, size };
        drawItemIcon(ui.canvas, area, held.id);
        ui.stackLabel(area, held);
        ui.tooltip({});
    }
}

void PackScreen::quickMove(Session& session, ItemStack& stack, bool own, std::size_t index)
{
    Inventory& pack = session.inventory;
    if (!own) {
        stack.count = static_cast<std::uint8_t>(stack.count - pack.add(stack));
        if (stack.count == 0)
            stack = {};
        return;
    }
    if (station.kind == Station::Chest) {
        moveInto(session.chestAt(station.cell).slots, stack);
        return;
    }
    if (station.kind == Station::Furnace) {
        Furnace& furnace = session.furnaceAt(station.cell);
        const bool cooks = smeltingOf(stack.id).has_value();
        if (cooks || fuelSecondsOf(stack.id) > 0.0f)
            moveInto({ cooks ? &furnace.input : &furnace.fuel, 1 }, stack);
        return;
    }
    const ItemDefinition& item = itemDefinition(stack.id);
    if (item.armor != ArmorSlot::None && pack.armor[static_cast<std::size_t>(item.armor)].empty()) {
        std::swap(stack, pack.armor[static_cast<std::size_t>(item.armor)]);
        return;
    }
    if (item.tool == ToolKind::Shield && pack.offhand.empty()) {
        std::swap(stack, pack.offhand);
        return;
    }
    const std::span<ItemStack> slots(pack.slots);
    moveInto(index < kHotbarSize ? slots.subspan(kHotbarSize) : slots.first(kHotbarSize), stack);
}

void PackScreen::useSlot(Ui& ui, Session& session, const Area& area, ItemStack& stack, bool own, std::size_t index)
{
    if (!ui.slot(area, stack, own && index == session.inventory.selected))
        return;
    if (const std::optional<std::size_t> key = numberKey(ui); key && held.empty()) {
        std::swap(stack, session.inventory.slots[*key]);
        return;
    }
    if (ui.input().clicked && ui.input().shift && !stack.empty())
        quickMove(session, stack, own, index);
    else if (ui.input().clicked || ui.input().secondary)
        clickSlot(stack, held, ui.input().secondary);
}

void PackScreen::packSlots(Ui& ui, Session& session, float x, float y)
{
    Inventory& pack = session.inventory;
    for (std::size_t i = kHotbarSize; i < kPackSize; ++i)
        useSlot(ui, session, slotAt(ui, x, y, i % 9, i / 9 - 1), pack.slots[i], true, i);
    for (std::size_t i = 0; i < kHotbarSize; ++i)
        useSlot(ui, session, slotAt(ui, x, y + ui.px(10), i, 3), pack.slots[i], true, i);
}

bool PackScreen::takeResult(Ui& ui, Session& session, ItemStack& from)
{
    if (from.empty() || !(ui.input().clicked || ui.input().secondary))
        return false;
    if (ui.input().shift) {
        if (!session.inventory.hasRoomFor(from))
            return false;
        session.inventory.add(from);
        from = {};
        return true;
    }
    if (held.empty()) {
        held = from;
        from = {};
        return true;
    }
    if (!sameKind(held, from) || held.count + from.count > maxStackOf(held.id))
        return false;
    held.count = static_cast<std::uint8_t>(held.count + from.count);
    from = {};
    return true;
}

void PackScreen::craftingGrid(Ui& ui, Session& session, float x, float y, std::size_t side)
{
    for (std::size_t i = 0; i < side * side; ++i) {
        const Area area = slotAt(ui, x, y, i % side, i / side);
        if (ui.slot(area, grid[i])) {
            if (ui.input().clicked && ui.input().shift && !grid[i].empty()) {
                quickMove(session, grid[i], false, 0);
            } else if (ui.input().clicked || ui.input().secondary) {
                clickSlot(grid[i], held, ui.input().secondary);
            }
        }
    }
    const float middle = y + ui.px(0.5f * (kPitch * static_cast<float>(side) - 4.0f));
    const float after = x + ui.px(kPitch * static_cast<float>(side) + 8.0f);
    ui.icon(Icon::Arrow, { after, middle - ui.px(13), ui.px(26), ui.px(26) }, Palette::kSoft);
    const std::span<ItemStack> cells(grid.data(), side * side);
    const Recipe* recipe = matchRecipe(cells, side);
    ItemStack result = recipe ? session.finished(recipe->result) : ItemStack{};
    const Area out{ after + ui.px(38), middle - ui.px(28), ui.px(56), ui.px(56) };
    if (!ui.slot(out, result, recipe != nullptr) || !recipe)
        return;
    int rounds = ui.input().shift ? 64 : 1;
    while (rounds-- > 0) {
        const ItemStack made = result;
        if (!takeResult(ui, session, result))
            break;
        consumeGrid(cells);
        session.craft(*recipe, made);
        recipe = matchRecipe(cells, side);
        if (!recipe || recipe->result.id != made.id)
            break;
        result = session.finished(recipe->result);
    }
}

void PackScreen::recipeBook(Ui& ui, Session& session, const Area& area)
{
    ui.canvas.letters(area.x, area.y + ui.px(4), "Recipes", ui.style(16, Palette::kInk, Face::Title));
    const float tabWidth = (area.width - ui.px(12)) / static_cast<float>(kRecipePages);
    for (std::size_t i = 0; i < kRecipePages; ++i) {
        const Area tab{ area.x + static_cast<float>(i) * (tabWidth + ui.px(4)), area.y + ui.px(16), tabWidth, ui.px(28) };
        if (ui.tab(tab, kPageNames[i], page == i && search.empty())) {
            page = i;
            offset = 0;
            search.clear();
        }
    }
    if (ui.field("recipes", { area.x, area.y + ui.px(50), area.width - ui.px(142), ui.px(32) }, search, "Search…", 24))
        offset = 0;
    ui.toggle({ area.right() - ui.px(136), area.y + ui.px(50), ui.px(136), ui.px(32) }, "Ready", onlyReady);

    const bool atTable = station.kind == Station::Table;
    struct Row {
        const Recipe* recipe;
        bool ready;
    };
    std::vector<Row> rows;
    for (const Recipe& recipe : recipes()) {
        if (search.empty() ? recipe.page != static_cast<RecipePage>(page) : !contains(itemName(recipe.result.id), search))
            continue;
        const bool ready = canCraft(recipe, session.inventory) && (atTable || !recipe.needsTable());
        if (ready || !onlyReady)
            rows.push_back({ &recipe, ready });
    }
    std::stable_sort(rows.begin(), rows.end(), [](const Row& a, const Row& b) { return a.ready > b.ready; });

    const float rowHeight = ui.px(44);
    const Area list{ area.x, area.y + ui.px(90), area.width, area.height - ui.px(90) };
    const int shown = std::max(1, static_cast<int>(list.height / rowHeight));
    offset = ui.scrolled(list, offset, static_cast<int>(rows.size()), shown);
    if (rows.empty())
        ui.canvas.centered(area.centerX(), list.y + ui.px(40), onlyReady ? "Gather more materials" : "No recipe found",
                           ui.style(14, Palette::kFaint));
    for (int i = 0; i < shown && offset + i < static_cast<int>(rows.size()); ++i) {
        const Row& row = rows[static_cast<std::size_t>(offset + i)];
        const Recipe& recipe = *row.recipe;
        const Area line{ list.x, list.y + static_cast<float>(i) * rowHeight, list.width - ui.px(14), rowHeight - ui.px(4) };
        const bool over = ui.hovered(line);
        ui.canvas.panel(line, ui.px(7), over && row.ready ? colorOf(0x3a4c5c, 0.9f) : colorOf(0x18202a, row.ready ? 0.9f : 0.5f));
        const float alpha = row.ready ? 1.0f : 0.45f;
        drawItemIcon(ui.canvas, { line.x + ui.px(5), line.y + ui.px(4), ui.px(32), ui.px(32) }, recipe.result.id, alpha);
        const std::string name = itemName(recipe.result.id) + (recipe.result.count > 1 ? " x" + std::to_string(recipe.result.count) : "");
        const std::vector<Need> needs = needsOf(recipe);
        const float needsWidth = ui.px(34.0f * static_cast<float>(needs.size()));
        const Lettering lettering = ui.style(13.5f, faded(Palette::kInk, alpha));
        ui.canvas.letters(line.x + ui.px(44), ui.canvas.middleBaseline(line, lettering),
                          ui.canvas.fitted(name, lettering, line.width - ui.px(54) - needsWidth), lettering);
        float x = line.right() - needsWidth - ui.px(4);
        for (const Need& need : needs) {
            const Area icon{ x, line.y + ui.px(5), ui.px(28), ui.px(28) };
            drawItemIcon(ui.canvas, icon, need.what.example(), alpha);
            const int have = session.inventory.count([&need](ItemId id) { return need.what.accepts(id); });
            ui.canvas.rightAligned(icon.right() + ui.px(3), icon.bottom() + ui.px(3), std::to_string(need.amount),
                                   ui.style(12.5f, have >= need.amount ? Palette::kInk : colorOf(0xff8a75), Face::Title, 0.95f));
            x += ui.px(34);
        }
        if (!over)
            continue;
        std::vector<std::string> lines = describeStack(session.finished(recipe.result));
        for (const Need& need : needs) {
            const int have = session.inventory.count([&need](ItemId id) { return need.what.accepts(id); });
            lines.push_back(std::to_string(need.amount) + " x " + need.what.name() + "  (you have " + std::to_string(have) + ")");
        }
        if (recipe.needsTable() && !atTable)
            lines.emplace_back("Needs a crafting table");
        else if (row.ready)
            lines.emplace_back("Click to craft, Shift+click to craft many");
        ui.tooltip(std::move(lines));
        if (!row.ready || !ui.input().clicked)
            continue;
        int rounds = ui.input().shift ? std::max(1, maxStackOf(recipe.result.id) / recipe.result.count) : 1;
        while (rounds-- > 0) {
            const ItemStack made = session.finished(recipe.result);
            if (!craftFromPack(recipe, session.inventory, made))
                break;
            session.craft(recipe, made);
        }
    }
}

void PackScreen::furnace(Ui& ui, Session& session, const Area& area)
{
    Furnace& fire = session.furnaceAt(station.cell);
    const float x = area.x + ui.px(96);
    const float y = area.y + ui.px(6);
    useSlot(ui, session, { x, y, ui.px(kSlot), ui.px(kSlot) }, fire.input, false);
    useSlot(ui, session, { x, y + ui.px(104), ui.px(kSlot), ui.px(kSlot) }, fire.fuel, false);
    const Area flame{ x + ui.px(9), y + ui.px(60), ui.px(28), ui.px(28) };
    ui.icon(Icon::Flame, flame, colorOf(0xffffff, 0.09f));
    if (fire.lit())
        ui.icon(Icon::Flame, flame,
                colorOf(0xff9a3c, 0.35f + 0.65f * std::clamp(fire.burning / std::max(fire.burnTotal, 0.1f), 0.0f, 1.0f)));
    const Area arrow{ x + ui.px(76), y + ui.px(52), ui.px(44), ui.px(44) };
    ui.icon(Icon::Arrow, arrow, colorOf(0xffffff, 0.09f));
    ui.icon(Icon::Arrow, arrow, Palette::kGold, 0.0f, fire.cooked / kSmeltSeconds);
    const Area out{ x + ui.px(148), y + ui.px(46), ui.px(56), ui.px(56) };
    const ItemId made = fire.output.id;
    if (ui.slot(out, fire.output) && takeResult(ui, session, fire.output)) {
        session.collectSmelting(fire);
        session.feat(Feat::Got, made);
    }
    const Lettering text = ui.style(12.5f, Palette::kFaint);
    ui.canvas.rightAligned(x - ui.px(12), y + ui.px(28), "Smelt", text);
    ui.canvas.rightAligned(x - ui.px(12), y + ui.px(132), "Fuel", text);
}

void PackScreen::chest(Ui& ui, Session& session, float x, float y)
{
    Chest& box = session.chestAt(station.cell);
    for (std::size_t i = 0; i < kChestSlots; ++i)
        useSlot(ui, session, slotAt(ui, x, y, i % 9, i / 9), box.slots[i], false);
}

void PackScreen::figure(Ui& ui, const Session& session, const Area& area)
{
    ui.canvas.panel(area, ui.px(8), Palette::kWell);
    ui.canvas.frame(area, ui.px(8), std::max(1.0f, ui.px(1)), Palette::kLine);
    const float turn = std::clamp((ui.input().x - area.centerX()) / ui.px(420), -1.0f, 1.0f);
    const float tilt = std::clamp((ui.input().y - area.y - ui.px(40)) / ui.px(420), -1.0f, 1.0f);
    Engine::Render::AvatarPose pose;
    pose.heading = 0.0f;
    pose[Engine::Render::AvatarPart::Head] = { 0.45f * tilt, 0.5f * turn, 0.0f };
    pose[Engine::Render::AvatarPart::LeftUpperArm] = { 0.03f * std::sin(ui.clock() * 1.6f), 0.0f, 0.05f };
    pose[Engine::Render::AvatarPart::RightUpperArm] = { -0.03f * std::sin(ui.clock() * 1.6f), 0.0f, -0.05f };
    const Engine::Render::AvatarBuild body = Engine::Render::buildAvatar(pose, glm::vec3(0.0f), 1.0f, 0.0f);
    std::vector<Engine::Render::AvatarInstance> parts(body.parts.begin(), body.parts.end());
    appendArmor(parts, body, session.inventory);
    drawFigure(ui.canvas, area.inset(ui.px(8)), parts, 0.35f + 0.5f * turn, 1.95f);
}

void PackScreen::survival(Ui& ui, Session& session)
{
    const bool withBook = station.kind == Station::Pack || station.kind == Station::Table;
    const float width = ui.px(withBook ? 920.0f : 498.0f);
    const float height = ui.px(478);
    const Area window{ std::round(0.5f * (ui.width() - width)), std::round(0.5f * (ui.height() - height)), width, height };
    constexpr std::array<std::string_view, 5> titles{ "", "Pack", "Crafting Table", "Furnace", "Chest" };
    ui.window(window, titles[static_cast<std::size_t>(station.kind)]);
    const float x = window.x + ui.px(24);
    const float top = window.y + ui.px(66);
    const float packY = window.y + ui.px(252);

    if (station.kind == Station::Pack) {
        constexpr std::array<std::string_view, kArmorSlots> names{ "Helmet", "Chestplate", "Leggings", "Boots" };
        for (std::size_t i = 0; i < kArmorSlots; ++i) {
            const Area area{ x, top + ui.px(43.0f * static_cast<float>(i)), ui.px(40), ui.px(40) };
            ItemStack& worn = session.inventory.armor[i];
            const bool over = ui.slot(area, worn);
            if (worn.empty()) {
                ui.icon(Icon::Shield, area.inset(ui.px(12)), colorOf(0xffffff, 0.12f));
                if (over)
                    ui.tooltip({ std::string(names[i]) });
            }
            if (!over || !ui.input().clicked)
                continue;
            if (ui.input().shift && !worn.empty())
                quickMove(session, worn, false, 0);
            else if (held.empty() || itemDefinition(held.id).armor == static_cast<ArmorSlot>(i))
                std::swap(worn, held);
        }
        figure(ui, session, { x + ui.px(50), top, ui.px(116), ui.px(169) });
        const Area other{ x + ui.px(172), top + ui.px(129), ui.px(40), ui.px(40) };
        ItemStack& offhand = session.inventory.offhand;
        const bool overOther = ui.slot(other, offhand);
        if (offhand.empty()) {
            ui.icon(Icon::Shield, other.inset(ui.px(11)), colorOf(0xffffff, 0.12f));
            if (overOther)
                ui.tooltip({ "Other hand", "A shield goes here" });
        }
        if (overOther && ui.input().clicked) {
            if (ui.input().shift && !offhand.empty())
                quickMove(session, offhand, false, 0);
            else if (held.empty() || itemDefinition(held.id).tool == ToolKind::Shield)
                std::swap(offhand, held);
        }
        ui.canvas.letters(x + ui.px(222), top + ui.px(12), "Crafting", ui.style(13.5f, Palette::kSoft));
        craftingGrid(ui, session, x + ui.px(222), top + ui.px(28), 2);
        const LevelProgress level = levelOf(session.vitals.state.experience);
        ui.canvas.letters(x + ui.px(222), top + ui.px(160),
                          "Level " + std::to_string(level.level) + "   Armor " + std::to_string(session.inventory.protection()) +
                              "   Day " + std::to_string(session.day),
                          ui.style(13, Palette::kFaint));
    } else if (station.kind == Station::Table) {
        craftingGrid(ui, session, x + ui.px(74), top + ui.px(8), 3);
    } else if (station.kind == Station::Furnace) {
        furnace(ui, session, { x, top, ui.px(446), ui.px(160) });
    } else {
        chest(ui, session, x, top + ui.px(8));
    }
    packSlots(ui, session, x, packY);
    if (station.kind == Station::Pack)
        tabWanted = drawCharacterTabs(ui, session, window, CharacterTab::Pack);
    if (withBook)
        recipeBook(ui, session, { x + ui.px(476), window.y + ui.px(34), window.right() - x - ui.px(500), height - ui.px(56) });
    if (!held.empty() && ui.input().clicked && !ui.hovered(window)) {
        session.throwOut(held);
        held = {};
    }
}

void PackScreen::creative(Ui& ui, Session& session)
{
    using Engine::Voxel::kCreativeBlocks;
    using Engine::Voxel::kCreativeTabs;
    constexpr std::size_t kColumns = 14;
    constexpr std::size_t kRows = 7;
    const float width = ui.px(48.0f + kPitch * kColumns + 12.0f);
    const float height = ui.px(120.0f + kPitch * kRows + 84.0f);
    const Area window{ std::round(0.5f * (ui.width() - width)), std::round(0.5f * (ui.height() - height)), width, height };
    ui.window(window, "Blocks and Items");
    const float x = window.x + ui.px(24);
    if (ui.field("creative", { window.right() - ui.px(264), window.y + ui.px(12), ui.px(240), ui.px(32) }, search, "Search…", 24))
        offset = 0;

    const std::size_t tabs = kCreativeTabs.size() + 1;
    const float tabWidth = (width - ui.px(48.0f + 4.0f * static_cast<float>(tabs - 1))) / static_cast<float>(tabs);
    for (std::size_t i = 0; i < tabs; ++i) {
        const std::string name = i < kCreativeTabs.size() ? std::string(kCreativeTabs[i].name) : "Items";
        if (ui.tab({ x + static_cast<float>(i) * (tabWidth + ui.px(4)), window.y + ui.px(58), tabWidth, ui.px(28) }, name,
                   creativeTab == i && search.empty())) {
            creativeTab = i;
            offset = 0;
            search.clear();
        }
    }
    std::vector<ItemId> choices;
    const auto offer = [&](ItemId id) {
        if (contains(itemName(id), search))
            choices.push_back(id);
    };
    if (!search.empty() || creativeTab == kCreativeTabs.size())
        for (ItemId id = kFirstItem; id <= Items::LastItem; ++id)
            offer(id);
    if (!search.empty())
        for (const Engine::Voxel::BlockId id : kCreativeBlocks)
            offer(id);
    else if (creativeTab < kCreativeTabs.size())
        for (std::size_t i = 0; i < kCreativeTabs[creativeTab].count; ++i)
            offer(kCreativeBlocks[kCreativeTabs[creativeTab].first + i]);

    const float gridY = window.y + ui.px(98);
    const Area list{ x, gridY, width - ui.px(40), ui.px(kPitch * kRows) };
    const int rows = static_cast<int>((choices.size() + kColumns - 1) / kColumns);
    offset = ui.scrolled(list, offset, rows, static_cast<int>(kRows));
    Inventory& pack = session.inventory;
    for (std::size_t i = 0; i < kColumns * kRows; ++i) {
        const std::size_t index = static_cast<std::size_t>(offset) * kColumns + i;
        if (index >= choices.size())
            break;
        const ItemStack stack{ choices[index], 1, 0 };
        if (!ui.slot(slotAt(ui, x, gridY, i % kColumns, i / kColumns), stack, stack.id == pack.hand().id))
            continue;
        const std::optional<std::size_t> key = numberKey(ui);
        if (key)
            pack.slots[*key] = stack;
        else if (ui.input().clicked)
            pack.hand() = stack;
    }
    tabWanted = drawCharacterTabs(ui, session, window, CharacterTab::Pack);
    const float barX = window.centerX() - ui.px(0.5f * (kPitch * 9.0f - 4.0f));
    for (std::size_t i = 0; i < kHotbarSize; ++i) {
        const Area area = slotAt(ui, barX, gridY + ui.px(kPitch * kRows + 12.0f), i, 0);
        if (!ui.slot(area, pack.slots[i], i == pack.selected))
            continue;
        if (ui.input().clicked)
            pack.selected = i;
        else if (ui.input().secondary)
            pack.slots[i] = {};
    }
    ui.canvas.centered(window.centerX(), window.bottom() - ui.px(12),
                       "Click puts it in the marked slot · 1-9 picks a slot · right click empties one", ui.style(12.5f, Palette::kFaint));
}
}

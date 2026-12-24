#ifdef NDEBUG
#undef NDEBUG
#endif
#include "engine/voxel/ChunkManager.hpp"
#include "game/Dice.hpp"
#include "game/Session.hpp"
#include "game/ui/GameHud.hpp"
#include "game/ui/JournalScreen.hpp"
#include "game/ui/Menus.hpp"
#include "game/ui/PackScreen.hpp"
#include "game/world/WorldLibrary.hpp"

#include <algorithm>
#include <cassert>
#include <cmath>
#include <filesystem>
#include <iostream>
#include <map>

using namespace Game;
namespace fs = std::filesystem;

namespace {
constexpr std::size_t kMostVertices = 96 * 1024;
constexpr std::array<std::array<float, 2>, 5> kSizes{ { { 640, 360 }, { 1280, 720 }, { 1920, 1080 }, { 2560, 1440 }, { 1024, 1100 } } };

std::size_t checkCanvas(const Ui& ui)
{
    for (const Engine::Render::OverlayVertex& vertex : ui.canvas.vertices()) {
        assert(std::isfinite(vertex.x) && std::isfinite(vertex.y) && std::isfinite(vertex.u) && std::isfinite(vertex.v));
        assert(vertex.color.a >= 0.0f && vertex.color.a <= 1.001f);
    }
    assert(ui.canvas.vertices().size() < kMostVertices);
    return ui.canvas.vertices().size();
}

UiInput pointer(float x, float y, bool click = false)
{
    UiInput input;
    input.x = x;
    input.y = y;
    input.clicked = input.held = click;
    return input;
}

void testLetters(const Engine::Render::Font& font)
{
    using Engine::Render::Face;
    Engine::Render::InterfaceCanvas canvas(font);
    const Lettering style{ .size = 20.0f };
    for (const char32_t code : std::u32string(U"AaZz09ĀāČčĒēĢģĪīĶķĻļŅņŠšŪūŽž–…“”"))
        assert(font.has(code) && font.glyph(Face::Text, code).advance > 0.0f);
    for (char32_t icon = 0xE000; icon <= static_cast<char32_t>(Icon::Arrow); ++icon)
        assert(font.has(icon) && font.glyph(Face::Text, icon).width > 0);
    std::string text;
    Engine::Render::appendCharacter(text, U'ā');
    Engine::Render::appendCharacter(text, U'…');
    std::size_t at = 0;
    assert(Engine::Render::nextCharacter(text, at) == U'ā' && Engine::Render::nextCharacter(text, at) == U'…' && at == text.size());
    at = 0;
    assert(Engine::Render::nextCharacter("\xff\xc3", at) == U'?');

    const std::string story = "The quick brown fox jumps over the lazy dog and keeps running through Latvijas meži.";
    std::string joined;
    for (const std::string& line : canvas.wrap(story, style, 160.0f)) {
        assert(canvas.widthOf(line, style) <= 160.0f);
        joined += (joined.empty() ? "" : " ") + line;
    }
    assert(joined == story);
    for (const std::string& line : canvas.wrap(std::string(200, 'W'), style, 90.0f))
        assert(canvas.widthOf(line, style) <= 90.0f);
    assert(canvas.widthOf(canvas.fitted(story, style, 120.0f), style) <= 120.0f);
    assert(canvas.fitted("ok", style, 120.0f) == "ok");
}

void testFields(const Engine::Render::Font& font)
{
    Ui ui(font);
    std::string text;
    const Area area{ 100, 100, 200, 40 };
    const auto step = [&](const UiInput& input) {
        ui.begin(input, 1280, 720, 0.0f, 0.016f);
        return ui.field("name", area, text, "hint", 6);
    };
    step(pointer(150, 120, true));
    assert(ui.editing());
    UiInput typing = pointer(0, 0);
    typing.typed = U"Māja\n12345";
    assert(step(typing) && text == "Māja12");
    UiInput erase = pointer(0, 0);
    erase.keys = { UiKey::Left, UiKey::Left, UiKey::Backspace };
    assert(step(erase) && text == "Māj12");
    UiInput front = pointer(0, 0);
    front.keys = { UiKey::Home, UiKey::Delete };
    assert(step(front) && text == "āj12");
    UiInput paste = pointer(0, 0);
    paste.keys = { UiKey::End, UiKey::Paste };
    paste.clipboard = "žšņķ";
    assert(step(paste) && text == "āj12žš");
    step(pointer(900, 600, true));
    assert(!ui.editing());
    assert(!step(typing));

    std::string name = "New World";
    std::string seed;
    const auto both = [&](const UiInput& input) {
        ui.begin(input, 1280, 720, 0.0f, 0.016f);
        ui.field("first", area, name, "", 32);
        ui.field("second", { 400, 100, 200, 40 }, seed, "", 32);
    };
    ui.focus("first");
    both(pointer(0, 0));
    erase.keys.assign(5, UiKey::Backspace);
    both(erase);
    typing.typed = U"One";
    both(typing);
    assert(name == "New One" && seed.empty());
    both(pointer(450, 120, true));
    typing.typed = U"77";
    both(typing);
    assert(name == "New One" && seed == "77" && ui.editing("second"));
    typing.typed = U"abc";
    typing.keys = { UiKey::Backspace, UiKey::Backspace };
    typing.lettersBefore = { 0, 2 };
    both(typing);
    assert(seed == "7ac");
}

const fs::path& root()
{
    static const fs::path folder = fs::temp_directory_path() / "arkvion_interface_smoke";
    return folder;
}

void testMenus(const Engine::Render::Font& font)
{
    const WorldLibrary library(root() / "menus");
    for (int i = 0; i < 12; ++i)
        library.create({ .name = "World " + std::to_string(i), .hardcore = i % 3 == 0 });
    Menus menus(library);
    Ui ui(font);
    Engine::GraphicsSettings settings;
    Dice dice(11);
    for (const auto& [width, height] : kSizes) {
        for (const Page page : { Page::Title, Page::Worlds, Page::Create, Page::Rename, Page::Delete, Page::Options }) {
            menus.show(page);
            for (int frame = 0; frame < 150; ++frame) {
                UiInput input = pointer(dice.unit() * width, dice.unit() * height, dice.chance(0.5f));
                input.secondary = dice.chance(0.1f);
                input.scroll = static_cast<float>(dice.between(-1, 1));
                if (dice.chance(0.3f))
                    input.typed = U"aZ9 ž";
                if (dice.chance(0.1f))
                    input.keys = { std::array{ UiKey::Escape, UiKey::Enter, UiKey::Tab,
                                               UiKey::Backspace }[static_cast<std::size_t>(dice.between(0, 3))] };
                if (dice.chance(0.02f))
                    menus.message("A long problem. " + std::string(static_cast<std::size_t>(dice.between(0, 300)), 'x'));
                ui.begin(input, width, height, 0.0f, 0.016f);
                menus.draw(ui, nullptr, settings);
                ui.drawTooltip();
                checkCanvas(ui);
                assert(settings.fieldOfView >= 50.0f && settings.fieldOfView <= 110.0f);
                assert(settings.viewDistanceChunks >= Engine::kMinViewDistanceChunks &&
                       settings.viewDistanceChunks <= Engine::kMaxViewDistanceChunks);
                const std::string written = Engine::formatSettings(settings);
                const auto loaded = Engine::parseSettings(written);
                assert(loaded.warnings.empty() && Engine::formatSettings(loaded.settings) == written);
                if (menus.page() != page)
                    menus.show(page);
            }
        }
    }
}

std::map<ItemId, int> contentsOf(Session& session, const Engine::Voxel::Int3& chest)
{
    std::map<ItemId, int> total;
    const auto add = [&total](std::span<const ItemStack> stacks) {
        for (const ItemStack& stack : stacks)
            if (!stack.empty())
                total[stack.id] += stack.count;
    };
    add(session.inventory.slots);
    add(session.inventory.armor);
    add(session.chestAt(chest).slots);
    const Furnace& furnace = session.furnaceAt({ chest.x, chest.y, chest.z + 1 });
    add(std::array{ furnace.input, furnace.fuel, furnace.output });
    return total;
}

void testPack(const Engine::Render::Font& font)
{
    using namespace Engine::Voxel;
    ChunkManager world(1);
    const fs::path folder =
        WorldLibrary(root() / "pack").create({ .name = "Pack", .seedText = "4242", .commands = true, .monsters = false, .animals = false });
    Session session(world, folder, {});
    const glm::dvec3 feet = session.player.feetPosition();
    const Int3 chest{ static_cast<int>(std::floor(feet.x)) + 2, static_cast<int>(std::floor(feet.y + 0.01)),
                      static_cast<int>(std::floor(feet.z)) };
    world.setBlock(chest.x, chest.y, chest.z, Blocks::Chest);
    world.setBlock(chest.x, chest.y, chest.z + 1, Blocks::Furnace);
    for (const ItemStack& stack : { ItemStack{ Blocks::OakPlanks, 40, 0 },
                                    { Items::Coal, 30, 0 },
                                    { Items::RawIron, 12, 0 },
                                    { Items::IronHelmet, 1, 0 },
                                    { Items::DiamondSword, 1, 5 },
                                    { Items::Bread, 9, 0 },
                                    { Blocks::Poppy, 7, 0 },
                                    { Items::LeatherBoots, 1, 2 } })
        session.inventory.add(stack);

    Ui ui(font);
    PackScreen pack;
    Dice dice(5);
    for (const Station station : { Station::Chest, Station::Furnace }) {
        const std::map<ItemId, int> before = contentsOf(session, chest);
        const Int3 cell{ chest.x, chest.y, chest.z + (station == Station::Furnace ? 1 : 0) };
        pack.open({ station, cell });
        for (int frame = 0; frame < 9000; ++frame) {
            UiInput input = pointer(393.0f + 494.0f * dice.unit(), 123.0f + 474.0f * dice.unit(), dice.chance(0.7f));
            input.secondary = !input.clicked && dice.chance(0.6f);
            input.shift = dice.chance(0.25f);
            if (dice.chance(0.1f))
                input.typed = { static_cast<char32_t>(U'1' + dice.between(0, 8)) };
            ui.begin(input, 1280, 720, 0.0f, 0.016f);
            pack.update(ui, session);
            assert(pack.isOpen());
            checkCanvas(ui);
        }
        pack.close(session);
        assert(session.drops.count() == 0);
        assert(contentsOf(session, chest) == before);
        for (const ItemStack& stack : session.inventory.slots)
            assert(stack.empty() || (stack.count <= maxStackOf(stack.id) && isRealItem(stack.id)));
    }

    std::size_t largest = 0;
    for (const Station station : { Station::Pack, Station::Table }) {
        if (station == Station::Table)
            world.setBlock(chest.x, chest.y, chest.z, Blocks::CraftingTable);
        pack.open({ station, chest });
        for (int frame = 0; frame < 5000; ++frame) {
            UiInput input = pointer(170.0f + 940.0f * dice.unit(), 110.0f + 500.0f * dice.unit(), dice.chance(0.6f));
            input.secondary = !input.clicked && dice.chance(0.5f);
            input.shift = dice.chance(0.2f);
            input.scroll = static_cast<float>(dice.between(-1, 1));
            ui.begin(input, 1280, 720, 0.0f, 0.016f);
            pack.update(ui, session);
            largest = std::max(largest, checkCanvas(ui));
        }
        pack.close(session);
        for (const ItemStack& stack : session.inventory.slots)
            assert(stack.empty() || (stack.count <= maxStackOf(stack.id) && isRealItem(stack.id)));
    }
    assert(session.statistics.itemsCrafted > 0);

    JournalScreen journal;
    for (const Boon boon : { Boon::Executioner, Boon::Prospector })
        assert(!session.skills.has(boon));
    for (std::size_t skill = 0; skill < kSkills; ++skill)
        session.practise(static_cast<Skill>(skill), 40.0f * static_cast<float>(skill * skill));
    for (int i = 0; i < 40; ++i)
        session.chronicle.record(i / 4, "A long day of walking, digging, building and running away from things that glow in the dark");
    session.chronicle.attune({ 40, 70, 40 }, "Vaelwatch");
    session.chronicle.attune({ -9000, 70, 40 }, "Orenfall");
    session.chronicle.readNext();
    session.chronicle.readNext();
    session.announce("The Whispering Wood", "Woodland discovered", 0xf3b53f);
    session.update(0.03f, {}, nullptr);
    session.landmarks.push_back({ Landmark::Kind::Rift, session.player.feetPosition() + glm::dvec3(5.0, 0.0, 1.0), "Rift" });
    session.landmarks.push_back({ Landmark::Kind::Home, session.player.feetPosition(), "Home" });
    session.creatures.summon(MobKind::Zombie, session.player.feetPosition() + glm::dvec3(3.0, 0.0, 0.0), true);
    session.scene(1.6f, 1.0f, {});
    const int choices = session.skills.choicesWaiting();
    assert(choices > 0);
    bool wantedPack = false;
    for (const auto& [width, height] : kSizes) {
        for (const BookPage page : { BookPage::Skills, BookPage::Goals, BookPage::Story, BookPage::Travel }) {
            journal.open(page);
            for (int frame = 0; frame < 500; ++frame) {
                if (!journal.isOpen())
                    journal.open(page);
                session.popup(session.player.pose().position + glm::dvec3(dice.unit(), dice.unit(), dice.unit()), "42",
                              static_cast<Popup::Kind>(frame % 4));
                session.foe = session.creatures.all().empty() ? 0 : session.creatures.all().front().id;
                session.foeSeconds = 2.0f;
                session.hitMark = dice.unit();
                UiInput input = pointer(dice.unit() * width, dice.unit() * height, dice.chance(0.5f));
                input.scroll = static_cast<float>(dice.between(-2, 2));
                ui.begin(input, width, height, 0.0f, 0.016f);
                drawHud(ui, session, { .hint = frame % 2 == 0 });
                journal.update(ui, session);
                wantedPack |= journal.takePackWish();
                ui.drawTooltip();
                largest = std::max(largest, checkCanvas(ui));
            }
        }
    }
    assert(wantedPack && session.skills.choicesWaiting() < choices);

    session.setMode(GameMode::Creative);
    for (const auto& [width, height] : kSizes) {
        pack.open({ Station::Pack, {} });
        for (int frame = 0; frame < 400; ++frame) {
            UiInput input = pointer(dice.unit() * width, dice.unit() * height, dice.chance(0.6f));
            input.scroll = static_cast<float>(dice.between(-3, 3));
            if (dice.chance(0.02f))
                input.typed = U"o";
            ui.begin(input, width, height, 0.0f, 0.016f);
            pack.update(ui, session);
            drawHud(ui, session, {});
            drawNotices(ui, session);
            drawChat(ui, session, { .open = frame % 2 == 0, .text = "/give", .options = { "one", "two" } });
            ui.drawTooltip();
            largest = std::max(largest, checkCanvas(ui));
        }
        pack.close(session);
    }
    std::cout << "largest interface: " << largest << " vertices\n";
}
}

int main()
{
    fs::remove_all(root());
    const Engine::Render::Font font = Engine::Render::Font::load(fs::path(ARKVION_INTERFACE_DIR) / "letters.font");
    testLetters(font);
    testFields(font);
    testMenus(font);
    testPack(font);
    fs::remove_all(root());
    std::cout << "interface smoke passed\n";
    return 0;
}

#include "JournalScreen.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>

namespace Game {
namespace {
using Engine::Render::colorOf;
using Engine::Render::faded;

constexpr float kWidth = 920.0f;
constexpr float kHeight = 540.0f;

struct TabInfo {
    CharacterTab tab;
    std::string_view label;
};
constexpr std::array<TabInfo, 5> kTabs{ { { CharacterTab::Pack, "Pack  E" },
                                          { CharacterTab::Skills, "Skills  K" },
                                          { CharacterTab::Goals, "Goals  J" },
                                          { CharacterTab::Story, "Chronicle" },
                                          { CharacterTab::Travel, "Waystones" } } };

BookPage pageOf(CharacterTab tab)
{
    constexpr std::array<BookPage, 5> pages{ BookPage::None, BookPage::Skills, BookPage::Goals, BookPage::Story, BookPage::Travel };
    return pages[static_cast<std::size_t>(tab)];
}

CharacterTab tabOf(BookPage page)
{
    return static_cast<CharacterTab>(static_cast<std::size_t>(page));
}

void meter(Ui& ui, const Area& area, float share, Color color)
{
    ui.canvas.panel(area, 0.5f * area.height, colorOf(0x04070b, 0.8f));
    if (share > 0.0f)
        ui.canvas.panel({ area.x, area.y, std::max(area.width * std::min(share, 1.0f), area.height), area.height }, 0.5f * area.height,
                        color);
}
}

std::optional<CharacterTab> drawCharacterTabs(Ui& ui, const Session& session, const Area& window, CharacterTab current)
{
    std::optional<CharacterTab> chosen;
    const float width = ui.px(126);
    const float gap = ui.px(6);
    float x = window.centerX() - 0.5f * (width * static_cast<float>(kTabs.size()) + gap * static_cast<float>(kTabs.size() - 1));
    const float y = window.y - ui.px(44);
    for (const TabInfo& info : kTabs) {
        const Area area{ x, y, width, ui.px(32) };
        if (ui.tab(area, info.label, info.tab == current) && info.tab != current)
            chosen = info.tab;
        if (info.tab == CharacterTab::Skills && session.skills.choicesWaiting() > 0) {
            const float glow = 0.6f + 0.4f * std::sin(ui.clock() * 5.0f);
            ui.canvas.panel({ area.right() - ui.px(9), area.y - ui.px(3), ui.px(11), ui.px(11) }, ui.px(6), faded(Palette::kCyan, glow));
        }
        x += width + gap;
    }
    return chosen;
}

void JournalScreen::open(BookPage wanted)
{
    page = wanted;
    offset = 0;
    leaf = 1000;
}

void JournalScreen::update(Ui& ui, Session& session)
{
    ui.dim(0.6f);
    const float width = ui.px(kWidth);
    const float height = ui.px(kHeight);
    const Area window{ std::round(0.5f * (ui.width() - width)), std::round(0.5f * (ui.height() - height) + ui.px(18)), width, height };
    constexpr std::array<std::string_view, 5> titles{ "", "Skills", "Goals", "Chronicle", "Waystones" };
    ui.window(window, titles[static_cast<std::size_t>(page)]);
    const std::optional<CharacterTab> wanted = drawCharacterTabs(ui, session, window, tabOf(page));
    switch (page) {
        case BookPage::Skills:
            skillPage(ui, session, window);
            break;
        case BookPage::Goals:
            goalPage(ui, session, window);
            break;
        case BookPage::Story:
            storyPage(ui, session, window);
            break;
        case BookPage::Travel:
            travelPage(ui, session, window);
            break;
        case BookPage::None:
            break;
    }
    if (wanted == CharacterTab::Pack) {
        packWanted = true;
        close();
    } else if (wanted) {
        open(pageOf(*wanted));
    }
    if (ui.pressed(UiKey::Escape))
        close();
}

void JournalScreen::skillPage(Ui& ui, Session& session, const Area& window)
{
    const int waiting = session.skills.choicesWaiting();
    ui.canvas.rightAligned(window.right() - ui.px(24), window.y + ui.px(37),
                           waiting > 0 ? "Click a glowing perk to choose your way" : "Skills grow by doing. Nothing is locked.",
                           ui.style(14, waiting > 0 ? Palette::kCyan : Palette::kSoft));
    const float gap = ui.px(10);
    const float cellWidth = 0.5f * (window.width - ui.px(48) - gap);
    const float cellHeight = (window.height - ui.px(66) - ui.px(20) - 3.0f * gap) / 4.0f;
    for (std::size_t i = 0; i < kSkills; ++i) {
        const auto skill = static_cast<Skill>(i);
        const SkillInfo& info = skillInfo(skill);
        const SkillProgress progress = session.skills.progress(skill);
        const Area cell{ window.x + ui.px(24) + static_cast<float>(i % 2) * (cellWidth + gap),
                         window.y + ui.px(66) + static_cast<float>(i / 2) * (cellHeight + gap), cellWidth, cellHeight };
        const Color accent = colorOf(info.color);
        ui.canvas.panel(cell, ui.px(9), colorOf(0x131c27, 0.94f));
        ui.canvas.frame(cell, ui.px(9), std::max(1.0f, ui.px(1)), Palette::kLine);
        ui.canvas.panel({ cell.x, cell.y + ui.px(10), ui.px(3), cell.height - ui.px(20) }, ui.px(1.5f), accent);
        drawItemIcon(ui.canvas, { cell.x + ui.px(12), cell.y + ui.px(8), ui.px(38), ui.px(38) }, info.icon);
        ui.canvas.letters(cell.x + ui.px(60), cell.y + ui.px(23), info.name, ui.style(16, Palette::kInk, Face::Title));
        ui.canvas.rightAligned(cell.right() - ui.px(12), cell.y + ui.px(23), std::to_string(progress.level),
                               ui.style(19, accent, Face::Title));
        const Area line{ cell.x + ui.px(60), cell.y + ui.px(33), cell.width - ui.px(72), ui.px(5) };
        meter(ui, line, progress.share(), accent);
        const Lettering small = ui.style(11.5f, Palette::kSoft);
        ui.canvas.letters(cell.x + ui.px(60), cell.y + ui.px(53), ui.canvas.fitted(info.trains, small, cell.width - ui.px(76)), small);
        const Area head{ cell.x, cell.y, cell.width, ui.px(58) };
        if (ui.hovered(head))
            ui.tooltip({ std::string(info.name) + " " + std::to_string(progress.level), std::string(info.trains),
                         "Every level: " + std::string(info.everyLevel),
                         progress.level == kMostSkillLevel
                             ? std::string("Mastered")
                             : std::to_string(progress.into) + " of " + std::to_string(progress.needed) + " to the next level" });
        const float chipGap = ui.px(6);
        const float chipWidth = (cell.width - ui.px(24) - 3.0f * chipGap) / 4.0f;
        float x = cell.x + ui.px(12);
        for (const Perk& perk : perks()) {
            if (perk.skill != skill)
                continue;
            const Area chip{ x, cell.bottom() - ui.px(36), chipWidth, ui.px(27) };
            x += chipWidth + chipGap;
            const bool owned = session.skills.has(perk.boon);
            const bool choice = session.skills.waiting(perk);
            const bool over = ui.hovered(chip);
            const float pulse = 0.5f + 0.5f * std::sin(ui.clock() * 5.0f);
            if (choice)
                ui.canvas.glow(chip, ui.px(8), faded(Palette::kCyan, 0.18f + 0.22f * pulse));
            ui.canvas.panel(chip, ui.px(7),
                            owned ? faded(accent, 0.28f) : (choice ? colorOf(over ? 0x245a78 : 0x17394e, 0.95f) : colorOf(0x0a1018, 0.9f)));
            ui.canvas.frame(chip, ui.px(7), std::max(1.0f, ui.px(1.2f)),
                            owned ? faded(accent, 0.9f) : (choice ? faded(Palette::kCyan, 0.6f + 0.4f * pulse) : Palette::kLine));
            const Lettering lettering = ui.style(11.5f, owned || choice ? Palette::kInk : Palette::kFaint);
            const std::string label =
                owned || choice ? std::string(perk.name) : std::to_string(perk.level) + " · " + std::string(perk.name);
            ui.canvas.centered(chip.centerX(), ui.canvas.middleBaseline(chip, lettering),
                               ui.canvas.fitted(label, lettering, chip.width - ui.px(8)), lettering);
            if (!over)
                continue;
            const bool passed = !owned && !choice && progress.level >= perk.level;
            ui.tooltip({ std::string(perk.name), std::string(perk.text),
                         owned ? std::string("You have this")
                               : (choice ? std::string("Click to choose. The other one is given up.")
                                         : (passed ? std::string("You chose the other way")
                                                   : "Unlocks at level " + std::to_string(perk.level) +
                                                         (perk.level == kPerkLevels[1] ? ", one of two" : ""))) });
            if (choice && ui.input().clicked)
                session.choosePerk(perk.boon);
        }
    }
}

void JournalScreen::goalPage(Ui& ui, const Session& session, const Area& window)
{
    ui.canvas.rightAligned(window.right() - ui.px(24), window.y + ui.px(38),
                           std::to_string(session.journal.doneCount()) + " of " + std::to_string(goals().size()),
                           ui.style(16, Palette::kGold, Face::Title));
    const float left = window.x + ui.px(24);
    const float width = window.width - ui.px(48);
    const float rowHeight = ui.px(64);
    const Area list{ left, window.y + ui.px(66), width, window.height - ui.px(84) };
    const int rows = static_cast<int>((goals().size() + 1) / 2);
    const int shown = std::max(1, static_cast<int>(list.height / rowHeight));
    offset = ui.scrolled(list, offset, rows, shown);
    const Goal* next = session.journal.next();
    for (int i = 0; i < shown * 2; ++i) {
        const auto index = static_cast<std::size_t>(offset * 2 + i);
        if (index >= goals().size())
            break;
        const Goal& goal = goals()[index];
        const bool done = session.journal.done(goal);
        const float half = 0.5f * (width - ui.px(24));
        const Area cell{ left + static_cast<float>(i % 2) * (half + ui.px(8)), list.y + static_cast<float>(i / 2) * rowHeight, half,
                         rowHeight - ui.px(8) };
        ui.canvas.panel(cell, ui.px(8), colorOf(done ? 0x1d3324 : 0x131c27, 0.94f));
        ui.canvas.frame(cell, ui.px(8), std::max(1.0f, ui.px(1.2f)),
                        done ? faded(Palette::kGreen, 0.55f) : (&goal == next ? faded(Palette::kGold, 0.8f) : Palette::kLine));
        drawItemIcon(ui.canvas, { cell.x + ui.px(9), cell.y + ui.px(9), ui.px(38), ui.px(38) }, goal.icon,
                     done || &goal == next ? 1.0f : 0.6f);
        ui.canvas.letters(cell.x + ui.px(58), cell.y + ui.px(23), goal.title, ui.style(14.5f, done ? Palette::kGreen : Palette::kInk));
        const Lettering hint = ui.style(12, Palette::kSoft);
        ui.canvas.letters(cell.x + ui.px(58), cell.y + ui.px(42), ui.canvas.fitted(goal.hint, hint, cell.width - ui.px(70)), hint);
        if (done)
            ui.icon(Icon::Check, { cell.right() - ui.px(26), cell.y + ui.px(10), ui.px(14), ui.px(14) }, Palette::kGreen);
        else if (ui.hovered(cell))
            ui.tooltip({ std::string(goal.title), std::string(goal.hint), "+" + std::to_string(goal.experience) + " experience" });
    }
}

void JournalScreen::storyPage(Ui& ui, const Session& session, const Area& window)
{
    const Chronicle& book = session.chronicle;
    const float top = window.y + ui.px(66);
    const Area left{ window.x + ui.px(24), top, ui.px(400), window.height - ui.px(86) };
    const Area right{ left.right() + ui.px(24), top, window.right() - left.right() - ui.px(48), left.height };

    ui.canvas.letters(left.x, left.y + ui.px(10), "What you did", ui.style(14, Palette::kGold));
    const Area list{ left.x, left.y + ui.px(22), left.width, left.height - ui.px(22) };
    const float rowHeight = ui.px(30);
    const int total = static_cast<int>(book.deeds().size());
    const int shown = std::max(1, static_cast<int>(list.height / rowHeight));
    offset = ui.scrolled(list, offset, total, shown);
    if (total == 0)
        ui.canvas.letters(list.x, list.y + ui.px(26), "The first page is still empty.", ui.style(14, Palette::kFaint));
    int lastDay = -1;
    for (int i = 0; i < shown && offset + i < total; ++i) {
        const Deed& deed = book.deeds()[static_cast<std::size_t>(total - 1 - offset - i)];
        const float y = list.y + static_cast<float>(i) * rowHeight;
        if (deed.day != lastDay)
            ui.canvas.letters(list.x, y + ui.px(20), "Day " + std::to_string(deed.day), ui.style(12.5f, Palette::kCyan));
        lastDay = deed.day;
        const Lettering text = ui.style(13.5f, Palette::kInk);
        ui.canvas.letters(list.x + ui.px(62), y + ui.px(20), ui.canvas.fitted(deed.text, text, list.width - ui.px(80)), text);
    }

    ui.canvas.panel(right, ui.px(10), colorOf(0x131c27, 0.94f));
    ui.canvas.frame(right, ui.px(10), std::max(1.0f, ui.px(1)), Palette::kLine);
    if (book.pagesRead() == 0) {
        const Lettering text = ui.style(14, Palette::kSoft);
        float y = right.y + ui.px(56);
        ui.canvas.letters(right.x + ui.px(24), y - ui.px(14), "Unread", ui.style(20, Palette::kInk, Face::Title));
        for (const std::string& line : ui.canvas.wrap(
                 "The standing stones remember an older story. Touch one, and its first page is yours.", text, right.width - ui.px(48))) {
            y += ui.px(22);
            ui.canvas.letters(right.x + ui.px(24), y, line, text);
        }
        return;
    }
    leaf = std::min(leaf, book.pagesRead() - 1);
    const LorePage& shownPage = lorePages()[leaf];
    ui.canvas.letters(right.x + ui.px(24), right.y + ui.px(34),
                      "Page " + std::to_string(leaf + 1) + " of " + std::to_string(lorePages().size()), ui.style(12.5f, Palette::kCyan));
    ui.canvas.letters(right.x + ui.px(24), right.y + ui.px(66), shownPage.title, ui.style(24, Palette::kInk, Face::Title));
    const Lettering text = ui.style(16, colorOf(0xd6dee6));
    float y = right.y + ui.px(104);
    for (const std::string& line : ui.canvas.wrap(shownPage.text, text, right.width - ui.px(48))) {
        ui.canvas.letters(right.x + ui.px(24), y, line, text);
        y += ui.px(27);
    }
    const float buttons = right.bottom() - ui.px(52);
    if (ui.button({ right.x + ui.px(24), buttons, ui.px(120), ui.px(36) }, "Earlier", ButtonLook::Plain, leaf > 0))
        --leaf;
    if (ui.button({ right.right() - ui.px(144), buttons, ui.px(120), ui.px(36) }, "Later", ButtonLook::Plain, leaf + 1 < book.pagesRead()))
        ++leaf;
}

void JournalScreen::travelPage(Ui& ui, Session& session, const Area& window)
{
    const bool ready = session.mayTravel();
    ui.canvas.rightAligned(window.right() - ui.px(24), window.y + ui.px(37),
                           ready ? "Choose where to step out" : "Stand at a waystone to travel",
                           ui.style(14, ready ? Palette::kCyan : Palette::kSoft));
    const std::vector<FoundStone>& stones = session.chronicle.stones();
    const Area list{ window.x + ui.px(24), window.y + ui.px(66), window.width - ui.px(48), window.height - ui.px(90) };
    if (stones.empty()) {
        ui.canvas.centered(window.centerX(), window.centerY() - ui.px(10), "No stone knows you yet",
                           ui.style(20, Palette::kInk, Face::Title));
        ui.canvas.centered(window.centerX(), window.centerY() + ui.px(18),
                           session.rules.waystones ? "Follow the pale mark on the compass to find the first one."
                                                   : "This world was made before the stones were raised. New worlds have them.",
                           ui.style(14, Palette::kSoft));
        return;
    }
    const float rowHeight = ui.px(56);
    const int shown = std::max(1, static_cast<int>(list.height / rowHeight));
    offset = ui.scrolled(list, offset, static_cast<int>(stones.size()), shown);
    for (int i = 0; i < shown && offset + i < static_cast<int>(stones.size()); ++i) {
        const auto index = static_cast<std::size_t>(offset + i);
        const FoundStone& stone = stones[index];
        const Area row{ list.x, list.y + static_cast<float>(i) * rowHeight, list.width - ui.px(14), rowHeight - ui.px(8) };
        ui.canvas.panel(row, ui.px(8), colorOf(0x131c27, 0.94f));
        ui.canvas.frame(row, ui.px(8), std::max(1.0f, ui.px(1)), Palette::kLine);
        drawItemIcon(ui.canvas, { row.x + ui.px(10), row.y + ui.px(6), ui.px(36), ui.px(36) }, Engine::Voxel::Blocks::Waystone);
        ui.canvas.letters(row.x + ui.px(60), row.y + ui.px(21), "Waystone of " + stone.name, ui.style(15, Palette::kInk));
        const double away =
            glm::distance(session.player.feetPosition(), glm::dvec3(stone.heart.x + 0.5, stone.heart.y, stone.heart.z + 0.5));
        ui.canvas.letters(row.x + ui.px(60), row.y + ui.px(39), std::to_string(static_cast<int>(away)) + " m away",
                          ui.style(12.5f, Palette::kSoft));
        if (away < 9.0) {
            ui.canvas.rightAligned(row.right() - ui.px(16), row.centerY() + ui.px(5), "You are here", ui.style(13.5f, Palette::kCyan));
            continue;
        }
        if (ui.button({ row.right() - ui.px(126), row.y + ui.px(7), ui.px(114), row.height - ui.px(14) }, "Travel", ButtonLook::Primary,
                      ready) &&
            session.travel(index)) {
            close();
            return;
        }
    }
}
}

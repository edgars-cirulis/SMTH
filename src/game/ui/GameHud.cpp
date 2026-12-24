#include "GameHud.hpp"

#include <algorithm>
#include <cmath>

namespace Game {
namespace {
using Engine::Render::colorOf;
using Engine::Render::faded;

constexpr float kSlot = 50.0f;
constexpr float kGap = 4.0f;
constexpr float kPadding = 6.0f;
constexpr float kIconSize = 18.0f;
constexpr float kIconStep = 19.5f;
constexpr float kChatWidth = 460.0f;
constexpr float kChatSeconds = 8.0f;

void iconRow(Ui& ui,
             Icon icon,
             float x,
             float y,
             float step,
             float value,
             int count,
             Color full,
             Color empty,
             float trembleFrom,
             bool mirrored)
{
    const float size = ui.px(kIconSize);
    for (int i = 0; i < count; ++i) {
        const float left = mirrored ? x - static_cast<float>(i) * step - size : x + static_cast<float>(i) * step;
        const float shake = value <= trembleFrom ? ui.px(1.4f) * std::sin(ui.clock() * 19.0f + static_cast<float>(i * i) * 2.3f) : 0.0f;
        const Area area{ left, y + shake, size, size };
        ui.icon(icon, area.inset(-ui.px(2.2f)), { 0.0f, 0.0f, 0.0f, 0.62f });
        ui.icon(icon, area, empty);
        const float share = std::clamp(0.5f * value - static_cast<float>(i), 0.0f, 1.0f);
        const float stepped = std::ceil(share * 2.0f) * 0.5f;
        if (stepped <= 0.0f)
            continue;
        if (mirrored)
            ui.icon(icon, area, full, 1.0f - stepped, 1.0f);
        else
            ui.icon(icon, area, full, 0.0f, stepped);
    }
}

bool drawBoss(Ui& ui, const Session& session)
{
    const Mob* warden = session.creatures.warden();
    if (!warden || !warden->angry)
        return false;
    const float width = ui.px(440);
    const Area bar{ std::round(0.5f * (ui.width() - width)), ui.px(46), width, ui.px(9) };
    ui.canvas.centered(0.5f * ui.width(), ui.px(36), "Crypt Warden", ui.style(17, Palette::kInk, Face::Title, 0.8f));
    ui.canvas.panel({ bar.x - ui.px(2), bar.y - ui.px(2), bar.width + ui.px(4), bar.height + ui.px(4) }, ui.px(6),
                    { 0.0f, 0.0f, 0.0f, 0.65f });
    const float share = std::clamp(warden->health / traitsOf(MobKind::Warden).health, 0.0f, 1.0f);
    ui.canvas.panel({ bar.x, bar.y, std::max(bar.width * share, bar.height), bar.height }, ui.px(4.5f), Palette::kCyan);
    return true;
}

void drawVignette(Ui& ui, const Session& session)
{
    const float low = session.creative() ? 0.0f : std::clamp(1.0f - session.vitals.state.health / 6.0f, 0.0f, 1.0f);
    const float pulse = low * (0.20f + 0.08f * std::sin(ui.clock() * 4.0f));
    const float amount = std::max(0.55f * session.hurtFlash * session.hurtFlash, session.dead() ? 0.35f : pulse);
    if (amount <= 0.01f)
        return;
    const Color edge = colorOf(0x9c1410, amount);
    const Color clear = colorOf(0x9c1410, 0.0f);
    const float w = ui.width();
    const float h = ui.height();
    const float side = 0.24f * w;
    const float band = 0.30f * h;
    ui.canvas.sideways({ 0, 0, side, h }, edge, clear);
    ui.canvas.sideways({ w - side, 0, side, h }, clear, edge);
    ui.canvas.gradient({ 0, 0, w, band }, edge, clear);
    ui.canvas.gradient({ 0, h - band, w, band }, clear, edge);
}

void drawCrosshair(Ui& ui, const Session& session)
{
    const float x = std::round(0.5f * ui.width());
    const float y = std::round(0.5f * ui.height());
    const float arm = ui.px(8);
    const float thick = std::max(1.0f, std::round(ui.px(1)));
    const Color ink = session.aimedMob != 0 ? Palette::kGold : Color{ 1.0f, 1.0f, 1.0f, 0.92f };
    for (const float grow : { 1.0f, 0.0f }) {
        const Color color = grow > 0.0f ? Color{ 0.0f, 0.0f, 0.0f, 0.45f } : ink;
        ui.canvas.rect(x - arm - grow, y - thick - grow, 2.0f * (arm + grow), 2.0f * (thick + grow), color);
        ui.canvas.rect(x - thick - grow, y - arm - grow, 2.0f * (thick + grow), arm - thick, color);
        ui.canvas.rect(x - thick - grow, y + thick + grow, 2.0f * (thick + grow), arm - thick, color);
    }
    const float share = std::max(session.usingShare(), std::min(session.bowDraw(), 1.0f));
    if (share <= 0.0f)
        return;
    const Area bar{ x - ui.px(24), y + ui.px(18), ui.px(48), ui.px(4) };
    ui.canvas.panel(bar, ui.px(2), { 0.0f, 0.0f, 0.0f, 0.6f });
    ui.canvas.panel({ bar.x, bar.y, bar.width * share, bar.height }, ui.px(2), share >= 1.0f ? Palette::kGold : Palette::kInk);
}

void drawCompass(Ui& ui, const Session& session)
{
    const Goal* goal = session.creative() ? nullptr : session.journal.next();
    if (!goal)
        return;
    const Lettering heading = ui.style(13.5f, Palette::kGold, Face::Text, 0.8f);
    const Lettering text = ui.style(12.5f, faded(Palette::kInk, 0.85f), Face::Text, 0.8f);
    const float x = ui.px(16);
    ui.canvas.letters(x, ui.px(28), "Next goal: " + std::string(goal->title), heading);
    float y = ui.px(45);
    for (const std::string& line : ui.canvas.wrap(goal->hint, text, ui.px(290))) {
        ui.canvas.letters(x, y, line, text);
        y += ui.px(16);
    }
}

Color toneColor(Tone tone)
{
    switch (tone) {
        case Tone::Good:
            return Palette::kGreen;
        case Tone::Bad:
            return colorOf(0xff8a75);
        case Tone::Quiet:
            return Palette::kSoft;
        case Tone::Info:
            return colorOf(0xffd98a);
        case Tone::Said:
            break;
    }
    return Palette::kInk;
}
}

Area hotbarArea(const Ui& ui)
{
    const float width = ui.px(kSlot * 9.0f + kGap * 8.0f + 2.0f * kPadding);
    const float height = ui.px(kSlot + 2.0f * kPadding);
    return { std::round(0.5f * (ui.width() - width)), std::round(ui.height() - height - ui.px(10)), width, height };
}

float drawStatus(Ui& ui, const Session& session, const Area& bar)
{
    const VitalsState& vitals = session.vitals.state;
    const LevelProgress level = levelOf(vitals.experience);
    const Area track{ bar.x, bar.y - ui.px(12), bar.width, ui.px(6) };
    ui.canvas.panel(track, ui.px(3), { 0.0f, 0.0f, 0.0f, 0.6f });
    if (level.fraction > 0.0f)
        ui.canvas.panel({ track.x, track.y, std::max(track.width * level.fraction, track.height), track.height }, ui.px(3),
                        Palette::kGreen);
    if (level.level > 0)
        ui.canvas.centered(track.centerX(), track.y + ui.px(4), std::to_string(level.level),
                           ui.style(18, Palette::kGreen, Face::Title, 0.95f));

    const float rowY = track.y - ui.px(25);
    const float step = ui.px(kIconStep);
    const int hearts = static_cast<int>(std::ceil(0.5f * session.vitals.maxHealth()));
    const bool hurt = session.hurtFlash > 0.3f;
    const Color heart = hurt ? colorOf(0xffb0a4) : colorOf(0xe23c32);
    const Color hollow = colorOf(0x30100e, 0.85f);
    int rows = 0;
    for (int first = 0; first < hearts; first += 10, ++rows)
        iconRow(ui, Icon::Heart, bar.x, rowY - static_cast<float>(rows) * ui.px(20), step, vitals.health - 2.0f * static_cast<float>(first),
                std::min(10, hearts - first), heart, hollow, vitals.health <= 4.0f ? 100.0f : -1.0f, false);
    iconRow(ui, Icon::Food, bar.right(), rowY, step, vitals.hunger, 10, colorOf(0xe8842a), colorOf(0x2b1a0c, 0.85f), 4.0f, true);
    if (const int armor = session.inventory.protection(); armor > 0) {
        iconRow(ui, Icon::Shield, bar.x, rowY - static_cast<float>(rows) * ui.px(20), step, static_cast<float>(armor), 10,
                colorOf(0xc3ccd6), colorOf(0x1c2228, 0.8f), -1.0f, false);
        ++rows;
    }
    if (vitals.air < 0.999f)
        iconRow(ui, Icon::Bubble, bar.right(), rowY - ui.px(21), step, 20.0f * vitals.air, 10, colorOf(0x7fdcff), colorOf(0x0c2430, 0.0f),
                4.0f, true);
    return rowY - static_cast<float>(rows - 1) * ui.px(20);
}

void drawHud(Ui& ui, const Session& session, const HudChoices& choices)
{
    if (session.player.eyesInWater())
        ui.canvas.rect(0, 0, ui.width(), ui.height(), colorOf(0x0a4a6a, 0.10f));
    drawVignette(ui, session);
    if (session.sleeping > 0.0f)
        ui.dim(std::clamp(session.sleeping / 1.6f, 0.0f, 1.0f) * 0.98f);
    if (session.dead())
        return;
    if (session.cameraMode == CameraMode::FirstPerson)
        drawCrosshair(ui, session);
    const bool fighting = drawBoss(ui, session);

    const Area bar = hotbarArea(ui);
    ui.canvas.panel(bar, ui.px(10), colorOf(0x0b1016, 0.62f));
    ui.canvas.frame(bar, ui.px(10), std::max(1.0f, ui.px(1)), Palette::kLine);
    for (std::size_t i = 0; i < kHotbarSize; ++i) {
        const Area slot{ bar.x + ui.px(kPadding + static_cast<float>(i) * (kSlot + kGap)), bar.y + ui.px(kPadding), ui.px(kSlot),
                         ui.px(kSlot) };
        const bool selected = i == session.inventory.selected;
        ui.canvas.panel(slot, ui.px(7), selected ? colorOf(0x3a4a5a, 0.85f) : colorOf(0x05080c, 0.55f));
        const ItemStack& stack = session.inventory.slots[i];
        if (!stack.empty()) {
            drawItemIcon(ui.canvas, slot.inset(ui.px(selected ? 4.0f : 6.0f)), stack.id);
            if (!session.creative())
                ui.stackLabel(slot, stack);
        }
        if (selected)
            ui.canvas.frame({ slot.x - ui.px(1), slot.y - ui.px(1), slot.width + ui.px(2), slot.height + ui.px(2) }, ui.px(8), ui.px(2.2f),
                            Palette::kGold);
    }
    const float top = session.creative() ? bar.y : drawStatus(ui, session, bar);
    const float labelY = top - ui.px(12);
    const float label = std::clamp((2.6f - session.labelSeconds) / 0.6f, 0.0f, 1.0f);
    if (!session.inventory.hand().empty() && label > 0.0f)
        ui.canvas.centered(0.5f * ui.width(), labelY, itemName(session.inventory.hand().id),
                           ui.style(15, faded(Palette::kInk, label), Face::Text, 0.85f));
    if (session.loading)
        ui.canvas.centered(0.5f * ui.width(), 0.3f * ui.height(), "Loading terrain…", ui.style(18, Palette::kInk, Face::Title, 0.8f));
    if (session.saveFailed)
        ui.canvas.centered(0.5f * ui.width(), ui.px(24), "The world could not be saved", ui.style(15, Palette::kRed, Face::Text, 0.9f));
    if (!choices.details)
        drawCompass(ui, session);
    if (choices.hint && !fighting)
        ui.canvas.centered(0.5f * ui.width(), ui.px(24), "E  pack     T  chat     J  goals     F3  info     Esc  menu",
                           ui.style(14, faded(Palette::kInk, 0.9f), Face::Text, 0.85f));
}

void drawNotices(Ui& ui, const Session& session)
{
    float y = ui.px(18);
    for (const Notice& notice : session.notices) {
        const float in = std::clamp(notice.age / 0.35f, 0.0f, 1.0f);
        const float out = std::clamp((6.0f - notice.age) / 0.6f, 0.0f, 1.0f);
        const float shown = in * in * (3.0f - 2.0f * in) * out;
        const Lettering title = ui.style(15, faded(notice.goal ? Palette::kGold : Palette::kInk, shown));
        const Lettering text = ui.style(13, faded(Palette::kSoft, shown));
        const float width = std::max(ui.canvas.widthOf(notice.title, title), ui.canvas.widthOf(notice.text, text)) + ui.px(82);
        const Area box{ ui.width() - (width + ui.px(16)) * shown, y, width, ui.px(58) };
        ui.canvas.glow(box, ui.px(12), { 0.0f, 0.0f, 0.0f, 0.45f * shown });
        ui.canvas.panel(box, ui.px(9), colorOf(0x0c1218, 0.93f * shown));
        ui.canvas.frame(box, ui.px(9), std::max(1.0f, ui.px(1)),
                        faded(notice.goal ? Palette::kGold : Palette::kLine, notice.goal ? 0.6f * shown : shown));
        drawItemIcon(ui.canvas, { box.x + ui.px(10), box.y + ui.px(9), ui.px(40), ui.px(40) }, notice.icon, shown);
        ui.canvas.letters(box.x + ui.px(62), box.y + ui.px(25), notice.title, title);
        ui.canvas.letters(box.x + ui.px(62), box.y + ui.px(44), notice.text, text);
        y += (box.height + ui.px(8)) * std::min(in, out);
    }
}

void drawChat(Ui& ui, const Session& session, const ChatBox& box)
{
    const Lettering base = ui.style(14, Palette::kInk, Face::Text, 0.8f);
    const float left = ui.px(14);
    const float width = ui.px(kChatWidth);
    const float lineHeight = ui.px(20);
    float y = ui.height() - ui.px(box.open ? 62.0f : 118.0f);
    if (box.open) {
        const Area entry{ left, ui.height() - ui.px(48), ui.width() - 2.0f * left, ui.px(34) };
        if (!box.options.empty()) {
            const std::size_t shown = std::min<std::size_t>(box.options.size(), 8);
            const std::size_t first = box.option >= shown ? box.option - shown + 1 : 0;
            float optionWidth = ui.px(120);
            for (std::size_t i = 0; i < shown; ++i)
                optionWidth = std::max(optionWidth, ui.canvas.widthOf(box.options[first + i], base) + ui.px(24));
            const Area list{ entry.x + width + ui.px(14), entry.y - ui.px(8) - lineHeight * static_cast<float>(shown), optionWidth,
                             lineHeight * static_cast<float>(shown) + ui.px(6) };
            ui.canvas.panel(list, ui.px(7), colorOf(0x070b10, 0.88f));
            for (std::size_t i = 0; i < shown; ++i) {
                const bool chosen = first + i == box.option && box.completing;
                ui.canvas.letters(list.x + ui.px(12), list.y + ui.px(17) + lineHeight * static_cast<float>(i), box.options[first + i],
                                  ui.style(14, chosen ? Palette::kGold : Palette::kSoft));
            }
        }
    }
    int room = box.open ? 16 : 8;
    const auto& lines = session.chat.lines();
    for (auto line = lines.rbegin(); line != lines.rend() && room > 0; ++line) {
        const float alpha = box.open ? 1.0f : std::clamp((kChatSeconds - line->age) / 1.2f, 0.0f, 1.0f);
        if (alpha <= 0.0f)
            break;
        const std::vector<std::string> wrapped = ui.canvas.wrap(line->text, base, width - ui.px(20));
        for (auto part = wrapped.rbegin(); part != wrapped.rend() && room > 0; ++part, --room) {
            ui.canvas.rect(left, y - ui.px(15), width, lineHeight, { 0.0f, 0.0f, 0.0f, 0.42f * alpha });
            ui.canvas.letters(left + ui.px(10), y, *part,
                              { .face = Face::Text, .size = base.size, .color = faded(toneColor(line->tone), alpha), .shadow = 0.8f });
            y -= lineHeight;
        }
    }
}
}

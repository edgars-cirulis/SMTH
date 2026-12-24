#include "GameHud.hpp"

#include "engine/voxel/Blocks.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <string_view>

namespace Game {
namespace {
using Engine::Render::colorOf;
using Engine::Render::faded;
using Engine::Render::Point;

constexpr float kSlot = 48.0f;
constexpr float kGap = 5.0f;
constexpr float kPadding = 6.0f;
constexpr float kChatWidth = 460.0f;
constexpr float kChatSeconds = 8.0f;
constexpr float kPi = std::numbers::pi_v<float>;
constexpr float kCompassHalf = 1.15f;
constexpr int kPips = 24;

const Color kRiftColor = colorOf(0xc77bff);
const Color kBack = colorOf(0x070d14, 0.62f);

float shownPoints(float amount)
{
    return std::ceil(5.0f * amount);
}

void diamond(Ui& ui, float x, float y, float radius, Color color)
{
    ui.canvas.quad({ Point{ x, y - radius }, Point{ x + radius, y }, Point{ x, y + radius }, Point{ x - radius, y } }, color);
}

void bar(Ui& ui, const Area& area, float share, Color color, Color back = colorOf(0x04070b, 0.72f))
{
    const float radius = 0.5f * area.height;
    ui.canvas.panel(area.inset(-ui.px(1.5f)), radius + ui.px(1.5f), back);
    if (share > 0.0f)
        ui.canvas.panel({ area.x, area.y, std::max(area.width * std::min(share, 1.0f), area.height), area.height }, radius, color);
}

struct MarkLook {
    Color color;
    float size;
};

MarkLook lookOf(Landmark::Kind kind, float clock)
{
    const float pulse = 0.5f + 0.5f * std::sin(clock * 4.0f);
    switch (kind) {
        case Landmark::Kind::Home:
            return { Palette::kGold, 5.0f };
        case Landmark::Kind::Stone:
            return { Palette::kCyan, 5.0f };
        case Landmark::Kind::Glimmer:
            return { faded(Palette::kInk, 0.65f + 0.35f * pulse), 5.5f };
        case Landmark::Kind::Village:
            return { colorOf(0xffd98a), 4.5f };
        case Landmark::Kind::Crypt:
            return { colorOf(0x7fa8b8), 4.5f };
        case Landmark::Kind::Rift:
            return { faded(kRiftColor, 0.7f + 0.3f * pulse), 6.5f };
    }
    return { Palette::kInk, 5.0f };
}

float bearingOf(const Session& session, const glm::dvec3& place)
{
    const glm::dvec3 way = place - session.player.feetPosition();
    return std::remainder(static_cast<float>(std::atan2(way.z, way.x)) - session.player.pose().yaw, 2.0f * kPi);
}

void drawCompass(Ui& ui, const Session& session)
{
    const float half = ui.px(215);
    const float middle = 0.5f * ui.width();
    const float y = ui.px(28);
    const auto place = [&](float bearing) { return middle + half * bearing / kCompassHalf; };
    const auto shade = [](float bearing) { return std::clamp(1.35f * (1.0f - std::abs(bearing) / kCompassHalf), 0.0f, 1.0f); };
    const Color clear = colorOf(0x070d14, 0.0f);
    ui.canvas.sideways({ middle - half, y - ui.px(14), half, ui.px(28) }, clear, kBack);
    ui.canvas.sideways({ middle, y - ui.px(14), half, ui.px(28) }, kBack, clear);
    constexpr std::array<std::string_view, 8> names{ "E", "SE", "S", "SW", "W", "NW", "N", "NE" };
    for (int step = 0; step < 24; ++step) {
        const float bearing = std::remainder(static_cast<float>(step) * kPi / 12.0f - session.player.pose().yaw, 2.0f * kPi);
        if (std::abs(bearing) >= kCompassHalf)
            continue;
        const float alpha = shade(bearing);
        if (step % 3 == 0) {
            const bool main = step % 6 == 0;
            ui.canvas.centered(place(bearing), y + ui.px(main ? 5.5f : 4.5f), names[static_cast<std::size_t>(step / 3)],
                               ui.style(main ? 15.0f : 11.0f, faded(main ? Palette::kInk : Palette::kSoft, alpha), Face::Title, 0.8f));
        } else {
            ui.canvas.rect(std::round(place(bearing)), y - ui.px(3), std::max(1.0f, ui.px(1)), ui.px(6),
                           faded(Palette::kSoft, 0.6f * alpha));
        }
    }
    const Landmark* closest = nullptr;
    float closestBearing = 0.16f;
    for (const Landmark& mark : session.landmarks) {
        const float bearing = bearingOf(session, mark.place);
        const MarkLook look = lookOf(mark.kind, ui.clock());
        const bool urgent = mark.kind == Landmark::Kind::Rift || mark.kind == Landmark::Kind::Glimmer;
        if (std::abs(bearing) >= kCompassHalf && !urgent)
            continue;
        const float held = std::clamp(bearing, -0.98f * kCompassHalf, 0.98f * kCompassHalf);
        const float alpha = urgent ? std::max(0.55f, shade(held)) : shade(held);
        const float at = place(held);
        const float below = y + ui.px(17);
        diamond(ui, at, below, ui.px(look.size + 1.8f), { 0.0f, 0.0f, 0.0f, 0.55f * alpha });
        diamond(ui, at, below, ui.px(look.size), faded(look.color, look.color.a * alpha));
        if (std::abs(bearing) < closestBearing) {
            closestBearing = std::abs(bearing);
            closest = &mark;
        }
    }
    ui.canvas.quad({ Point{ middle - ui.px(5), y - ui.px(17) }, Point{ middle + ui.px(5), y - ui.px(17) },
                     Point{ middle + ui.px(0.5f), y - ui.px(11) }, Point{ middle - ui.px(0.5f), y - ui.px(11) } },
                   Palette::kCyan);
    if (closest) {
        const double away = glm::distance(closest->place, session.player.feetPosition());
        ui.canvas.centered(middle, y + ui.px(39), closest->name + "  ·  " + std::to_string(static_cast<int>(away)) + " m",
                           ui.style(12.5f, faded(Palette::kInk, 0.92f), Face::Text, 0.85f));
    }
}

bool drawBoss(Ui& ui, const Session& session)
{
    const Mob* warden = session.creatures.warden();
    if (!warden || !warden->angry)
        return false;
    const float width = ui.px(460);
    const Area area{ std::round(0.5f * (ui.width() - width)), ui.px(98), width, ui.px(10) };
    ui.canvas.centered(0.5f * ui.width(), ui.px(90), "Crypt Warden", ui.style(18, Palette::kInk, Face::Title, 0.8f));
    bar(ui, area, warden->health / warden->fullHealth(), Palette::kCyan);
    for (const float share : { 0.3f, 0.6f })
        ui.canvas.rect(area.x + share * area.width, area.y, std::max(1.0f, ui.px(1.5f)), area.height, colorOf(0x04070b, 0.9f));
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
    const float charge = session.fighter.chargeShare();
    const float gap = ui.px(5.0f + 7.0f * (1.0f - charge) * (charge > 0.0f ? 1.0f : 0.0f));
    const float arm = ui.px(5);
    const float thick = std::max(1.0f, std::round(ui.px(1)));
    const Color ink = session.aimedMob != 0 ? Palette::kGold : (charge >= 1.0f ? Palette::kCyan : Color{ 1.0f, 1.0f, 1.0f, 0.92f });
    for (const float grow : { 1.0f, 0.0f }) {
        const Color color = grow > 0.0f ? Color{ 0.0f, 0.0f, 0.0f, 0.42f } : ink;
        const float reach = arm + 2.0f * grow;
        const float wide = 2.0f * (thick + grow);
        ui.canvas.rect(x - thick - grow, y - thick - grow, wide, wide, color);
        ui.canvas.rect(x - gap - arm - grow, y - thick - grow, reach, wide, color);
        ui.canvas.rect(x + gap - grow, y - thick - grow, reach, wide, color);
        ui.canvas.rect(x - thick - grow, y - gap - arm - grow, wide, reach, color);
        ui.canvas.rect(x - thick - grow, y + gap - grow, wide, reach, color);
    }
    if (session.hitMark > 0.0f) {
        const Color mark = faded(session.hitStrong ? Palette::kGold : Palette::kInk, session.hitMark);
        const float in = ui.px(7.0f + 5.0f * (1.0f - session.hitMark));
        const float out = in + ui.px(session.hitStrong ? 9.0f : 6.0f);
        const float w = ui.px(1.1f);
        for (const float sx : { -1.0f, 1.0f })
            for (const float sy : { -1.0f, 1.0f })
                ui.canvas.quad(
                    { Point{ x + sx * in + w * sy, y + sy * in - w * sx }, Point{ x + sx * out + w * sy, y + sy * out - w * sx },
                      Point{ x + sx * out - w * sy, y + sy * out + w * sx }, Point{ x + sx * in - w * sy, y + sy * in + w * sx } },
                    mark);
    }
    if (session.guardShare() > 0.05f)
        ui.icon(Icon::Shield, { x - ui.px(11), y + ui.px(22), ui.px(22), ui.px(22) }, faded(Palette::kInk, 0.9f * session.guardShare()));
    const float share = std::max(session.usingShare(), std::min(session.bowDraw(), 1.0f));
    if (share > 0.0f)
        bar(ui, { x - ui.px(26), y + ui.px(24), ui.px(52), ui.px(4) }, share, share >= 1.0f ? Palette::kGold : Palette::kInk);
}

void drawPrompt(Ui& ui, const Session& session)
{
    const std::string words = session.promptFor();
    if (words.empty())
        return;
    const Lettering lettering = ui.style(13.5f, Palette::kInk);
    const float width = ui.canvas.widthOf(words, lettering) + ui.px(44);
    const Area pill{ std::round(0.5f * (ui.width() - width)), std::round(0.5f * ui.height() + ui.px(46)), width, ui.px(28) };
    ui.canvas.panel(pill, ui.px(14), colorOf(0x070d14, 0.78f));
    ui.canvas.frame(pill, ui.px(14), std::max(1.0f, ui.px(1)), faded(Palette::kCyan, 0.45f));
    const Area mouse{ pill.x + ui.px(12), pill.centerY() - ui.px(7.5f), ui.px(11), ui.px(15) };
    ui.canvas.frame(mouse, ui.px(5), std::max(1.0f, ui.px(1.2f)), Palette::kSoft);
    ui.canvas.panel({ mouse.centerX(), mouse.y + ui.px(1.5f), ui.px(4), ui.px(6) }, ui.px(2), Palette::kCyan);
    ui.canvas.letters(pill.x + ui.px(32), ui.canvas.middleBaseline(pill, lettering), words, lettering);
}

void drawTracker(Ui& ui, const Session& session)
{
    std::string kicker;
    std::string title;
    std::string text;
    Color accent = Palette::kGold;
    const Goal* goal = session.creative() ? nullptr : session.journal.next();
    if (session.rift.open()) {
        accent = kRiftColor;
        kicker = "Rift";
        if (session.rift.dangerous()) {
            title = session.rift.wave == 0 ? "Something is coming"
                                           : "Wave " + std::to_string(session.rift.wave) + " of " + std::to_string(session.rift.waves);
            text = session.rift.left > 0 ? std::to_string(session.rift.left) + " still standing" : "Catch your breath";
        } else {
            title = "The sky has torn";
            text = "Go to the tear and stand your ground until it closes.";
        }
    } else if (goal) {
        kicker = "Next goal";
        title = goal->title;
        text = goal->hint;
    } else {
        return;
    }
    const Lettering body = ui.style(12.5f, faded(Palette::kInk, 0.86f), Face::Text, 0.8f);
    const std::vector<std::string> lines = ui.canvas.wrap(text, body, ui.px(270));
    const float height = ui.px(48.0f + 16.0f * static_cast<float>(lines.size()));
    const Area card{ ui.px(16), ui.px(16), ui.px(320), height };
    ui.canvas.sideways(card, colorOf(0x070d14, 0.66f), colorOf(0x070d14, 0.0f));
    ui.canvas.rect(card.x, card.y, ui.px(3), card.height, accent);
    ui.canvas.letters(card.x + ui.px(14), card.y + ui.px(18), kicker, ui.style(11.5f, accent, Face::Text, 0.7f));
    ui.canvas.letters(card.x + ui.px(14), card.y + ui.px(35), title, ui.style(15.5f, Palette::kInk, Face::Title, 0.8f));
    float y = card.y + ui.px(52);
    for (const std::string& line : lines) {
        ui.canvas.letters(card.x + ui.px(14), y, line, body);
        y += ui.px(16);
    }
}

void drawBanner(Ui& ui, const Session& session)
{
    if (!session.banner)
        return;
    const Banner& banner = *session.banner;
    const float in = std::clamp(banner.age / 0.7f, 0.0f, 1.0f);
    const float shown = in * std::clamp((5.5f - banner.age) / 1.1f, 0.0f, 1.0f);
    if (shown <= 0.0f)
        return;
    const float middle = 0.5f * ui.width();
    const float y = 0.235f * ui.height();
    const Lettering title = ui.style(36, faded(Palette::kInk, shown), Face::Title, 0.8f);
    const Color tone = colorOf(banner.color);
    const Color soft{ 0.5f + 0.5f * tone.r, 0.5f + 0.5f * tone.g, 0.5f + 0.5f * tone.b, shown };
    const Lettering text = ui.style(16, soft, Face::Text, 0.95f);
    const float width = std::max(ui.canvas.widthOf(banner.title, title), ui.canvas.widthOf(banner.text, text));
    ui.canvas.glow({ middle - 0.5f * width, y - ui.px(26), width, ui.px(52) }, ui.px(60), { 0.0f, 0.0f, 0.0f, 0.42f * shown });
    ui.canvas.centered(middle, y, banner.title, title);
    ui.canvas.centered(middle, y + ui.px(30), banner.text, text);
    const float eased = in * in * (3.0f - 2.0f * in);
    const float line = ui.px(150) * eased;
    const Color bright = faded(colorOf(banner.color), 0.9f * shown);
    const Color clear = faded(colorOf(banner.color), 0.0f);
    const float level = y + ui.px(12);
    ui.canvas.sideways({ middle - ui.px(12) - line, level, line, std::max(1.0f, ui.px(1.5f)) }, clear, bright);
    ui.canvas.sideways({ middle + ui.px(12), level, line, std::max(1.0f, ui.px(1.5f)) }, bright, clear);
    diamond(ui, middle, level + ui.px(0.5f), ui.px(4.5f), bright);
}

void drawFoe(Ui& ui, const Session& session)
{
    if (session.foeSeconds <= 0.0f)
        return;
    const auto& all = session.creatures.all();
    const auto found = std::find_if(all.begin(), all.end(), [&](const Mob& mob) { return mob.id == session.foe; });
    if (found == all.end() || !found->alive() || found->kind == MobKind::Warden)
        return;
    const std::optional<glm::vec2> at = session.onScreen(found->body.position + glm::dvec3(0.0, found->body.height + 0.42, 0.0));
    if (!at)
        return;
    const float alpha = std::min(session.foeSeconds, 1.0f);
    const float x = at->x * ui.width();
    const float y = std::max(at->y * ui.height(), ui.px(84));
    const Color ink = found->champion ? (found->summoned ? kRiftColor : Palette::kGold) : Palette::kInk;
    ui.canvas.centered(x, y - ui.px(6), found->title(), ui.style(13, faded(ink, alpha), Face::Text, 0.9f));
    const Color blood = found->tame ? Palette::kGreen : (traitsOf(found->kind).hostile || found->angry ? Palette::kRed : colorOf(0xd9c27a));
    const float width = ui.px(found->champion ? 120.0f : 86.0f);
    bar(ui, { x - 0.5f * width, y, width, ui.px(5) }, found->health / found->fullHealth(), faded(blood, alpha),
        colorOf(0x04070b, 0.72f * alpha));
    if (found->exposed > 0.0f)
        ui.canvas.centered(x, y + ui.px(20), "Exposed", ui.style(12, faded(Palette::kGold, alpha), Face::Text, 0.9f));
}

void drawPopups(Ui& ui, const Session& session)
{
    for (const Popup& shown : session.popups) {
        const std::optional<glm::vec2> at = session.onScreen(shown.place);
        if (!at)
            continue;
        const float share = shown.age / 1.1f;
        const float alpha = std::clamp(2.2f * (1.0f - share), 0.0f, 1.0f);
        const float rise = 46.0f * (1.0f - (1.0f - share) * (1.0f - share));
        const bool strong = shown.kind == Popup::Kind::Strong;
        const bool words = shown.kind == Popup::Kind::Guard || shown.kind == Popup::Kind::Harm;
        const float burst = 1.0f + 0.7f * std::max(0.0f, 1.0f - shown.age / 0.12f);
        const Color color =
            shown.kind == Popup::Kind::Harm ? Palette::kRed : (words ? Palette::kCyan : (strong ? Palette::kGold : Palette::kInk));
        ui.canvas.centered(at->x * ui.width() + ui.px(22.0f * shown.drift * (0.4f + share)), at->y * ui.height() - ui.px(rise), shown.text,
                           ui.style((strong ? 24.0f : (words ? 16.0f : 18.0f)) * burst, faded(color, alpha), Face::Title, 0.95f));
    }
}

void drawVitals(Ui& ui, const Session& session)
{
    const VitalsState& vitals = session.vitals.state;
    const LevelProgress level = levelOf(vitals.experience);
    const float radius = ui.px(34);
    const float x = ui.px(18) + radius;
    const float y = ui.height() - ui.px(18) - radius;
    ui.canvas.sideways({ ui.px(8), y - radius - ui.px(6), ui.px(350), 2.0f * radius + ui.px(12) }, colorOf(0x070d14, 0.60f),
                       colorOf(0x070d14, 0.0f));
    ui.canvas.panel({ x - radius + ui.px(6), y - radius + ui.px(6), 2.0f * radius - ui.px(12), 2.0f * radius - ui.px(12) }, radius,
                    colorOf(0x0c1622, 0.95f));
    for (int i = 0; i < kPips; ++i) {
        const float angle = 2.0f * kPi * static_cast<float>(i) / static_cast<float>(kPips) - 0.5f * kPi;
        const bool lit = static_cast<float>(i) < level.fraction * static_cast<float>(kPips);
        const float size = ui.px(lit ? 4.6f : 3.0f);
        ui.canvas.panel({ x + (radius - ui.px(2)) * std::cos(angle) - 0.5f * size, y + (radius - ui.px(2)) * std::sin(angle) - 0.5f * size,
                          size, size },
                        size, lit ? Palette::kCyan : colorOf(0x4a5a68, 0.7f));
    }
    ui.canvas.centered(x, y + ui.px(8), std::to_string(level.level), ui.style(25, Palette::kInk, Face::Title));

    const float left = x + radius + ui.px(16);
    const float width = ui.px(216);
    const float most = session.vitals.maxHealth();
    const bool low = vitals.health <= 5.0f;
    const Color blood = session.hurtFlash > 0.35f
                            ? colorOf(0xffb0a4)
                            : (low ? colorOf(0xff4a38, 0.75f + 0.25f * std::sin(ui.clock() * 9.0f)) : colorOf(0xd8463a));
    const Area health{ left, y - ui.px(25), width, ui.px(15) };
    bar(ui, health, vitals.health / most, blood);
    ui.canvas.sideways(
        { health.x + ui.px(3), health.y + ui.px(2), std::max(0.0f, health.width * vitals.health / most - ui.px(6)), ui.px(3) },
        { 1.0f, 1.0f, 1.0f, 0.22f }, { 1.0f, 1.0f, 1.0f, 0.10f });
    const Lettering digits = ui.style(12.5f, Palette::kInk, Face::Title, 0.9f);
    ui.canvas.centered(
        health.centerX(), ui.canvas.middleBaseline(health, digits),
        std::to_string(static_cast<int>(shownPoints(vitals.health))) + " / " + std::to_string(static_cast<int>(shownPoints(most))), digits);
    const Area stamina{ left, health.bottom() + ui.px(7), width * 0.86f, ui.px(7) };
    const bool winded = session.fighter.winded();
    bar(ui, stamina, session.fighter.stamina() / Fighter::kFullStamina,
        winded ? colorOf(0x8c94a0, 0.6f + 0.3f * std::sin(ui.clock() * 11.0f)) : colorOf(0xf0c94a));
    const Area food{ left + ui.px(20), stamina.bottom() + ui.px(9), width * 0.86f - ui.px(20), ui.px(6) };
    const bool hungry = vitals.hunger <= 6.0f;
    const Color grain = hungry ? colorOf(0xff8a4a, 0.7f + 0.3f * std::sin(ui.clock() * 6.0f)) : colorOf(0xd98a3c);
    ui.icon(Icon::Food, { left, food.centerY() - ui.px(7.5f), ui.px(15), ui.px(15) }, grain);
    bar(ui, food, vitals.hunger / Vitals::kFullHunger, grain);
    if (const int armor = session.inventory.protection(); armor > 0) {
        ui.icon(Icon::Shield, { health.right() + ui.px(10), health.centerY() - ui.px(9), ui.px(18), ui.px(18) }, colorOf(0xc3ccd6));
        ui.canvas.letters(health.right() + ui.px(33), health.centerY() + ui.px(5), std::to_string(armor),
                          ui.style(15, Palette::kInk, Face::Title, 0.9f));
    }
    if (vitals.air < 0.999f) {
        const Area air{ 0.5f * ui.width() - ui.px(80), 0.5f * ui.height() + ui.px(92), ui.px(160), ui.px(7) };
        bar(ui, air, vitals.air, vitals.air < 0.3f ? Palette::kRed : colorOf(0x7fdcff));
        ui.icon(Icon::Bubble, { air.x - ui.px(22), air.centerY() - ui.px(8), ui.px(16), ui.px(16) }, colorOf(0x7fdcff));
    }
}

void drawPractice(Ui& ui, const Session& session)
{
    float y = ui.height() - ui.px(30);
    for (std::size_t i = 0; i < kSkills; ++i) {
        const Practice& entry = session.practice[i];
        if (entry.age > 3.2f || entry.gained < 0.5f)
            continue;
        const auto skill = static_cast<Skill>(i);
        const SkillInfo& info = skillInfo(skill);
        const float alpha = std::clamp((3.2f - entry.age) / 0.6f, 0.0f, 1.0f);
        const Area row{ ui.width() - ui.px(208), y - ui.px(20), ui.px(192), ui.px(34) };
        ui.canvas.sideways({ row.x - ui.px(20), row.y, row.width + ui.px(36), row.height }, colorOf(0x070d14, 0.0f),
                           colorOf(0x070d14, 0.62f * alpha));
        drawItemIcon(ui.canvas, { row.x, row.y + ui.px(4), ui.px(26), ui.px(26) }, info.icon, alpha);
        ui.canvas.letters(row.x + ui.px(34), row.y + ui.px(16), std::string(info.name) + "  " + std::to_string(session.skills.level(skill)),
                          ui.style(13, faded(Palette::kInk, alpha), Face::Text, 0.8f));
        ui.canvas.rightAligned(row.right(), row.y + ui.px(16), "+" + std::to_string(static_cast<int>(std::lround(entry.gained))),
                               ui.style(13, faded(colorOf(info.color), alpha), Face::Title, 0.8f));
        bar(ui, { row.x + ui.px(34), row.y + ui.px(23), row.width - ui.px(34), ui.px(4) }, session.skills.progress(skill).share(),
            faded(colorOf(info.color), alpha), colorOf(0x04070b, 0.6f * alpha));
        y -= ui.px(40);
    }
}

void drawHotbar(Ui& ui, const Session& session)
{
    const Area area = hotbarArea(ui);
    for (std::size_t i = 0; i < kHotbarSize; ++i) {
        const bool selected = i == session.inventory.selected;
        const float lift = selected ? ui.px(5) : 0.0f;
        const Area slot{ area.x + ui.px(kPadding + static_cast<float>(i) * (kSlot + kGap)), area.y + ui.px(kPadding) - lift, ui.px(kSlot),
                         ui.px(kSlot) };
        const ItemStack& stack = session.inventory.slots[i];
        if (selected)
            ui.canvas.glow(slot, ui.px(12), faded(Palette::kCyan, 0.28f));
        ui.canvas.panel(slot, ui.px(9), selected ? colorOf(0x16324a, 0.88f) : kBack);
        ui.canvas.frame(slot, ui.px(9), std::max(1.0f, ui.px(selected ? 1.8f : 1.0f)), selected ? Palette::kCyan : Palette::kLine);
        ui.canvas.letters(slot.x + ui.px(5), slot.y + ui.px(13), std::to_string(i + 1),
                          ui.style(10, faded(selected ? Palette::kCyan : Palette::kSoft, 0.75f)));
        if (stack.empty())
            continue;
        if (stack.quality != Quality::Common)
            ui.canvas.panel({ slot.x + ui.px(10), slot.bottom() - ui.px(3.5f), slot.width - ui.px(20), ui.px(2.5f) }, ui.px(1.2f),
                            colorOf(qualityColor(stack.quality)));
        drawItemIcon(ui.canvas, slot.inset(ui.px(6)), stack.id);
        if (!session.creative())
            ui.stackLabel(slot, stack);
    }
    if (!session.inventory.offhand.empty()) {
        const Area slot{ area.x - ui.px(kSlot + 8.0f), area.y + ui.px(kPadding), ui.px(kSlot), ui.px(kSlot) };
        ui.canvas.panel(slot, ui.px(9), kBack);
        ui.canvas.frame(slot, ui.px(9), std::max(1.0f, ui.px(1)), session.fighter.guarding() ? Palette::kCyan : Palette::kLine);
        drawItemIcon(ui.canvas, slot.inset(ui.px(6)), session.inventory.offhand.id);
        ui.stackLabel(slot, session.inventory.offhand);
    }
    const float label = std::clamp((2.6f - session.labelSeconds) / 0.6f, 0.0f, 1.0f);
    const ItemStack& hand = session.inventory.hand();
    if (!hand.empty() && label > 0.0f)
        ui.canvas.centered(0.5f * ui.width(), area.y - ui.px(12), stackName(hand),
                           ui.style(15, faded(hand.quality == Quality::Common ? Palette::kInk : colorOf(qualityColor(hand.quality)), label),
                                    Face::Text, 0.85f));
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

void drawHud(Ui& ui, const Session& session, const HudChoices& choices)
{
    if (session.player.eyesInWater())
        ui.canvas.rect(0, 0, ui.width(), ui.height(), colorOf(0x0a4a6a, 0.10f));
    drawVignette(ui, session);
    if (session.sleeping > 0.0f)
        ui.dim(std::clamp(session.sleeping / 1.6f, 0.0f, 1.0f) * 0.98f);
    if (session.dead())
        return;
    drawFoe(ui, session);
    drawPopups(ui, session);
    if (session.cameraMode == CameraMode::FirstPerson)
        drawCrosshair(ui, session);
    drawPrompt(ui, session);
    const bool fighting = drawBoss(ui, session);
    drawHotbar(ui, session);
    if (!session.creative() && !choices.chatting)
        drawVitals(ui, session);
    drawPractice(ui, session);
    if (session.loading)
        ui.canvas.centered(0.5f * ui.width(), 0.3f * ui.height(), "Loading terrain…", ui.style(18, Palette::kInk, Face::Title, 0.8f));
    if (!choices.details) {
        drawCompass(ui, session);
        drawTracker(ui, session);
    }
    drawBanner(ui, session);
    if (session.saveFailed)
        ui.canvas.centered(0.5f * ui.width(), ui.px(92), "The world could not be saved", ui.style(15, Palette::kRed, Face::Text, 0.9f));
    else if (choices.hint && !fighting)
        ui.canvas.centered(0.5f * ui.width(), ui.px(92), "E  pack     K  skills     J  goals     F  dodge     T  chat     Esc  menu",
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

#include "Ui.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace Game {
namespace {
using Engine::Render::faded;

std::size_t previousCharacter(const std::string& text, std::size_t at)
{
    if (at == 0)
        return 0;
    --at;
    while (at > 0 && (static_cast<unsigned char>(text[at]) & 0xC0u) == 0x80u)
        --at;
    return at;
}

std::size_t followingCharacter(const std::string& text, std::size_t at)
{
    if (at >= text.size())
        return text.size();
    ++at;
    while (at < text.size() && (static_cast<unsigned char>(text[at]) & 0xC0u) == 0x80u)
        ++at;
    return at;
}

std::size_t characterCount(const std::string& text)
{
    return static_cast<std::size_t>(
        std::count_if(text.begin(), text.end(), [](char c) { return (static_cast<unsigned char>(c) & 0xC0u) != 0x80u; }));
}

Color mixed(Color a, Color b, float share)
{
    return { a.r + (b.r - a.r) * share, a.g + (b.g - a.g) * share, a.b + (b.b - a.b) * share, a.a + (b.a - a.a) * share };
}
}

bool UiInput::pressed(UiKey key) const
{
    return std::find(keys.begin(), keys.end(), key) != keys.end();
}

void Ui::begin(const UiInput& input, float width, float height, float wantedScale, float seconds)
{
    canvas.clear();
    now = input;
    screenWidth = width;
    screenHeight = height;
    const float fitted = std::min(width / 1180.0f, height / 700.0f);
    unit = std::clamp(wantedScale > 0.0f ? std::min(wantedScale, std::max(fitted, 0.5f)) : fitted, 0.5f, 4.0f);
    time += seconds;
    active = true;
    ticked = false;
    tip.clear();
    if (!input.held)
        dragged.clear();
    if (!std::exchange(focusSeen, false))
        focused.clear();
}

void Ui::dim(float amount)
{
    canvas.rect(0.0f, 0.0f, screenWidth, screenHeight, { 0.004f, 0.007f, 0.011f, amount });
}

void Ui::window(const Area& area, std::string_view title)
{
    canvas.glow({ area.x, area.y + px(8), area.width, area.height }, px(26), { 0.0f, 0.0f, 0.0f, 0.55f });
    canvas.panel(area, px(12), Palette::kPanel);
    canvas.frame(area, px(12), std::max(1.0f, px(1.2f)), Palette::kLine);
    brackets(area.inset(-px(5)), px(26), faded(Palette::kCyan, 0.75f));
    if (title.empty())
        return;
    const Lettering heading = style(21, Palette::kInk, Face::Title);
    canvas.letters(area.x + px(24), area.y + px(38), title, heading);
    canvas.sideways({ area.x + px(24), area.y + px(50), area.width - px(48), std::max(1.0f, px(1.6f)) }, faded(Palette::kCyan, 0.8f),
                    faded(Palette::kCyan, 0.0f));
}

void Ui::brackets(const Area& area, float length, Color color)
{
    const float thick = std::max(1.0f, px(1.6f));
    for (const bool right : { false, true }) {
        for (const bool low : { false, true }) {
            const float x = right ? area.right() - length : area.x;
            const float y = low ? area.bottom() - thick : area.y;
            canvas.rect(x, y, length, thick, color);
            canvas.rect(right ? area.right() - thick : area.x, low ? area.bottom() - length : area.y, thick, length, color);
        }
    }
}

bool Ui::button(const Area& area, std::string_view label, ButtonLook look, bool enabled, std::optional<Icon> symbol)
{
    const bool over = enabled && hovered(area);
    Color fill = Engine::Render::colorOf(0x26313d, 0.92f);
    Color ink = Palette::kInk;
    if (look == ButtonLook::Primary) {
        fill = Engine::Render::colorOf(0xd8932a, 0.98f);
        ink = Engine::Render::colorOf(0x1b1206);
    } else if (look == ButtonLook::Danger) {
        fill = Engine::Render::colorOf(0x8e2f26, 0.95f);
    } else if (look == ButtonLook::Quiet) {
        fill = Engine::Render::colorOf(0xffffff, 0.05f);
    }
    if (over) {
        fill = mixed(fill, look == ButtonLook::Primary ? Engine::Render::colorOf(0xffc14f) : Engine::Render::colorOf(0x47596b), 0.65f);
        fill.a = std::max(fill.a, 0.9f);
        canvas.glow(area, px(12), faded(look == ButtonLook::Primary ? Palette::kGold : Palette::kCyan, 0.16f));
    }
    if (!enabled) {
        fill.a *= 0.45f;
        ink = Palette::kFaint;
    }
    const bool sunk = over && now.held;
    const Area body = sunk ? Area{ area.x, area.y + px(1), area.width, area.height } : area;
    canvas.panel({ area.x, area.y + px(2.5f), area.width, area.height }, px(8), { 0.0f, 0.0f, 0.0f, 0.35f });
    canvas.panel(body, px(8), fill);
    canvas.frame(body, px(8), std::max(1.0f, px(1)), over ? faded(Palette::kInk, 0.35f) : Palette::kLine);
    const float height = std::min(area.height * 0.42f, px(17));
    const Lettering lettering{ .face = Face::Text, .size = height, .color = ink };
    const float iconSize = symbol ? height * 1.05f : 0.0f;
    const float gap = symbol && !label.empty() ? px(9) : 0.0f;
    const std::string shown = canvas.fitted(label, lettering, area.width - px(16) - iconSize - gap);
    const float total = canvas.widthOf(shown, lettering) + iconSize + gap;
    float x = std::round(body.centerX() - 0.5f * total);
    if (symbol) {
        icon(*symbol, { x, body.centerY() - 0.5f * iconSize, iconSize, iconSize }, ink);
        x += iconSize + gap;
    }
    canvas.letters(x, canvas.middleBaseline(body, lettering), shown, lettering);
    if (!over || !now.clicked)
        return false;
    press();
    return true;
}

bool Ui::toggle(const Area& area, std::string_view label, bool& value, bool enabled)
{
    const bool over = enabled && hovered(area);
    canvas.panel(area, px(8), over ? Engine::Render::colorOf(0x2c3947, 0.85f) : Engine::Render::colorOf(0x18202a, 0.80f));
    const Lettering lettering = style(15, enabled ? Palette::kInk : Palette::kFaint);
    canvas.letters(area.x + px(14), canvas.middleBaseline(area, lettering), canvas.fitted(label, lettering, area.width - px(84)),
                   lettering);
    const Area track{ area.right() - px(56), area.centerY() - px(10), px(42), px(20) };
    canvas.panel(track, px(10), value ? faded(Palette::kGold, enabled ? 0.95f : 0.4f) : Engine::Render::colorOf(0x05080c, 0.8f));
    const float knob = value ? track.right() - px(18) : track.x + px(2);
    canvas.panel({ knob, track.y + px(2), px(16), px(16) }, px(8), value ? Engine::Render::colorOf(0x1b1206) : Palette::kSoft);
    if (!over || !now.clicked)
        return false;
    value = !value;
    press();
    return true;
}

bool Ui::slider(const Area& area, std::string_view label, float& value, float low, float high, float step, std::string_view shown)
{
    const std::string id(label);
    const bool over = hovered(area);
    if (over && now.clicked) {
        dragged = id;
        press();
    }
    canvas.panel(area, px(8), over ? Engine::Render::colorOf(0x2c3947, 0.85f) : Engine::Render::colorOf(0x18202a, 0.80f));
    const Lettering lettering = style(15, Palette::kInk);
    const float baseline = area.y + px(20);
    canvas.letters(area.x + px(14), baseline, canvas.fitted(label, lettering, area.width * 0.6f), lettering);
    canvas.rightAligned(area.right() - px(14), baseline, shown, style(14, Palette::kGold));
    const Area track{ area.x + px(14), area.bottom() - px(14), area.width - px(28), px(5) };
    bool changed = false;
    if (dragged == id && now.held) {
        const float share = std::clamp((now.x - track.x) / track.width, 0.0f, 1.0f);
        const float wanted = std::clamp(low + std::round(share * (high - low) / step) * step, low, high);
        changed = std::abs(wanted - value) > 1.0e-6f;
        value = wanted;
    }
    const float share = std::clamp((value - low) / (high - low), 0.0f, 1.0f);
    canvas.panel(track, px(2.5f), Engine::Render::colorOf(0x05080c, 0.85f));
    canvas.panel({ track.x, track.y, std::max(track.width * share, px(5)), track.height }, px(2.5f), Palette::kGold);
    canvas.panel({ track.x + track.width * share - px(7), track.centerY() - px(7), px(14), px(14) }, px(7), Palette::kInk);
    return changed;
}

bool Ui::choice(const Area& area, std::string_view label, std::span<const std::string_view> names, std::size_t& value, bool enabled)
{
    const bool over = enabled && hovered(area);
    canvas.panel(area, px(8), over ? Engine::Render::colorOf(0x2c3947, 0.85f) : Engine::Render::colorOf(0x18202a, 0.80f));
    const Lettering lettering = style(15, enabled ? Palette::kInk : Palette::kFaint);
    const float baseline = canvas.middleBaseline(area, lettering);
    canvas.letters(area.x + px(14), baseline, label, lettering);
    const float arrows = px(9);
    icon(Icon::Play, { area.right() - px(22), area.centerY() - 0.5f * arrows, arrows, arrows }, enabled ? Palette::kSoft : Palette::kFaint);
    canvas.rightAligned(area.right() - px(32), baseline, names[std::min(value, names.size() - 1)],
                        style(15, enabled ? Palette::kGold : Palette::kFaint));
    if (!over || (!now.clicked && !now.secondary))
        return false;
    value = (value + (now.secondary ? names.size() - 1 : 1)) % names.size();
    press();
    return true;
}

void Ui::focus(std::string_view id)
{
    focused = id;
    focusSeen = true;
    caret = std::string::npos;
}

bool Ui::field(std::string_view id, const Area& area, std::string& text, std::string_view hint, std::size_t most)
{
    if (now.clicked && active) {
        if (area.contains(now.x, now.y)) {
            focused = id;
            caret = text.size();
        } else if (focused == id) {
            focused.clear();
        }
    }
    focusSeen |= focused == id;
    const bool mine = active && focused == id;
    if (mine)
        caret = std::min(caret, text.size());
    bool changed = false;
    if (mine) {
        const auto insert = [&](char32_t code) {
            if (code < 32 || code == 127 || characterCount(text) >= most || !canvas.fontInUse().has(code))
                return;
            std::string piece;
            Engine::Render::appendCharacter(piece, code);
            text.insert(caret, piece);
            caret += piece.size();
            changed = true;
        };
        std::size_t letter = 0;
        const auto type = [&](std::size_t end) {
            for (; letter < std::min(end, now.typed.size()); ++letter)
                insert(now.typed[letter]);
        };
        for (std::size_t i = 0; i < now.keys.size(); ++i) {
            const UiKey key = now.keys[i];
            type(i < now.lettersBefore.size() ? now.lettersBefore[i] : now.typed.size());
            if (key == UiKey::Backspace && caret > 0) {
                const std::size_t start = previousCharacter(text, caret);
                text.erase(start, caret - start);
                caret = start;
                changed = true;
            } else if (key == UiKey::Delete && caret < text.size()) {
                text.erase(caret, followingCharacter(text, caret) - caret);
                changed = true;
            } else if (key == UiKey::Left) {
                caret = previousCharacter(text, caret);
            } else if (key == UiKey::Right) {
                caret = followingCharacter(text, caret);
            } else if (key == UiKey::Home) {
                caret = 0;
            } else if (key == UiKey::End) {
                caret = text.size();
            } else if (key == UiKey::Paste) {
                for (std::size_t at = 0; at < now.clipboard.size();)
                    insert(Engine::Render::nextCharacter(now.clipboard, at));
            }
        }
        type(now.typed.size());
    }
    canvas.panel(area, px(8), Engine::Render::colorOf(0x05080c, 0.78f));
    canvas.frame(area, px(8), std::max(1.0f, px(1.2f)), mine ? faded(Palette::kGold, 0.9f) : Palette::kLine);
    const Lettering lettering = style(15, text.empty() ? Palette::kFaint : Palette::kInk);
    const float baseline = canvas.middleBaseline(area, lettering);
    const float room = area.width - px(26);
    std::size_t start = 0;
    while (mine && canvas.widthOf(std::string_view(text).substr(start, caret - start), lettering) > room)
        start = followingCharacter(text, start);
    std::string shown = text.substr(start);
    while (canvas.widthOf(shown, lettering) > room)
        shown.resize(previousCharacter(shown, shown.size()));
    canvas.letters(area.x + px(13), baseline, text.empty() ? hint : std::string_view(shown), lettering);
    if (mine && std::fmod(time, 1.0f) < 0.55f) {
        const float x = area.x + px(13) + canvas.widthOf(std::string_view(text).substr(start, caret - start), lettering);
        canvas.rect(std::round(x), area.y + 0.24f * area.height, std::max(1.0f, px(1.6f)), 0.52f * area.height, Palette::kGold);
    }
    return changed;
}

bool Ui::tab(const Area& area, std::string_view label, bool selected)
{
    const bool over = hovered(area);
    canvas.panel(area, px(7), selected ? faded(Palette::kGold, 0.95f) : Engine::Render::colorOf(over ? 0x33424f : 0x18202a, 0.85f));
    const Lettering lettering = style(13.5f, selected ? Engine::Render::colorOf(0x1b1206) : (over ? Palette::kInk : Palette::kSoft));
    canvas.centered(area.centerX(), canvas.middleBaseline(area, lettering), canvas.fitted(label, lettering, area.width - px(8)), lettering);
    if (!over || !now.clicked)
        return false;
    press();
    return true;
}

void Ui::icon(Icon which, const Area& area, Color color, float from, float to)
{
    std::string text;
    Engine::Render::appendCharacter(text, static_cast<char32_t>(which));
    canvas.symbol(area, text, color, from, to);
}

void Ui::stackLabel(const Area& area, const ItemStack& stack)
{
    if (stack.empty())
        return;
    if (stack.count > 1) {
        const Lettering count = style(14.5f, Palette::kInk, Face::Title, 0.9f);
        canvas.rightAligned(area.right() - px(3.5f), area.bottom() - px(4.5f), std::to_string(stack.count), count);
    }
    const int durability = stack.wear > 0 ? durabilityOf(stack) : 0;
    if (durability > 0) {
        const float share = 1.0f - static_cast<float>(stack.wear) / static_cast<float>(durability);
        const Area bar{ area.x + px(6), area.bottom() - px(7), area.width - px(12), px(3) };
        canvas.panel(bar, px(1.5f), { 0.0f, 0.0f, 0.0f, 0.8f });
        const Color color = share > 0.5f ? Palette::kGreen : (share > 0.2f ? Palette::kGold : Palette::kRed);
        canvas.panel({ bar.x, bar.y, std::max(bar.width * share, px(3)), bar.height }, px(1.5f), color);
    }
}

bool Ui::slot(const Area& area, const ItemStack& stack, bool selected)
{
    const bool over = hovered(area);
    canvas.panel(area, px(6), Palette::kWell);
    canvas.frame(area, px(6), std::max(1.0f, px(selected ? 2.0f : 1.0f)),
                 selected ? Palette::kGold : (over ? faded(Palette::kInk, 0.45f) : Palette::kLine));
    if (over)
        canvas.panel(area.inset(px(1)), px(5), { 1.0f, 1.0f, 1.0f, 0.07f });
    if (!stack.empty()) {
        if (stack.quality != Quality::Common)
            canvas.frame(area.inset(px(2)), px(5), std::max(1.0f, px(1.4f)),
                         faded(Engine::Render::colorOf(qualityColor(stack.quality)), 0.75f));
        drawItemIcon(canvas, area.inset(area.width * 0.12f), stack.id);
        stackLabel(area, stack);
        if (over)
            tooltip(describeStack(stack));
    }
    return over;
}

int Ui::scrolled(const Area& area, int offset, int total, int shown)
{
    const int most = std::max(0, total - shown);
    if (hovered(area) && now.scroll != 0.0f)
        offset -= static_cast<int>(now.scroll > 0.0f ? std::ceil(now.scroll) : std::floor(now.scroll));
    offset = std::clamp(offset, 0, most);
    if (most == 0)
        return offset;
    const Area rail{ area.right() - px(5), area.y, px(5), area.height };
    const float length = std::max(px(26), rail.height * static_cast<float>(shown) / static_cast<float>(total));
    const Area grip{ rail.x - px(6), area.y, px(14), area.height };
    if (hovered(grip) && now.clicked)
        dragged = "scroll";
    if (dragged == "scroll" && now.held && now.x >= grip.x - px(60) && now.x <= grip.right() + px(60)) {
        const float share = std::clamp((now.y - rail.y - 0.5f * length) / (rail.height - length), 0.0f, 1.0f);
        offset = static_cast<int>(std::lround(share * static_cast<float>(most)));
    }
    canvas.panel(rail, px(2.5f), { 1.0f, 1.0f, 1.0f, 0.06f });
    const float at = rail.y + (rail.height - length) * static_cast<float>(offset) / static_cast<float>(most);
    canvas.panel({ rail.x, at, rail.width, length }, px(2.5f), faded(Palette::kSoft, 0.8f));
    return offset;
}

void Ui::drawTooltip()
{
    if (tip.empty())
        return;
    const Lettering first = style(15, Palette::kInk);
    const Lettering rest = style(13, Palette::kSoft);
    float width = 0.0f;
    for (std::size_t i = 0; i < tip.size(); ++i)
        width = std::max(width, canvas.widthOf(tip[i], i == 0 ? first : rest));
    const float height = px(18) + px(19) * static_cast<float>(tip.size());
    Area box{ now.x + px(16), now.y + px(12), width + px(26), height };
    box.x = std::clamp(box.x, 0.0f, std::max(0.0f, screenWidth - box.width - px(6)));
    box.y = std::clamp(box.y, 0.0f, std::max(0.0f, screenHeight - box.height - px(6)));
    canvas.glow(box, px(10), { 0.0f, 0.0f, 0.0f, 0.5f });
    canvas.panel(box, px(7), Engine::Render::colorOf(0x0a0f15, 0.97f));
    canvas.frame(box, px(7), std::max(1.0f, px(1)), faded(Palette::kGold, 0.55f));
    for (std::size_t i = 0; i < tip.size(); ++i)
        canvas.letters(box.x + px(13), box.y + px(24) + px(19) * static_cast<float>(i), tip[i], i == 0 ? first : rest);
}

std::vector<std::string> describeStack(const ItemStack& stack)
{
    std::vector<std::string> lines{ stackName(stack) };
    const ItemDefinition& item = itemDefinition(stack.id);
    const auto number = [](float value) {
        std::string text = std::to_string(value);
        text.resize(text.find('.') + 2);
        return text.ends_with(".0") ? text.substr(0, text.size() - 2) : text;
    };
    const auto points = [](float value) { return std::to_string(static_cast<int>(std::lround(5.0f * value))); };
    if (strikes(item.tool) || item.tool == ToolKind::Staff)
        lines.push_back(points(damageOf(stack)) + " damage" +
                        (isBlade(item.tool) || item.tool == ToolKind::Staff ? "" : ", works " + number(item.speed) + "x faster"));
    if (item.tool == ToolKind::Dagger)
        lines.emplace_back("Fast. Nearly double damage from behind");
    if (item.tool == ToolKind::Greatsword)
        lines.emplace_back("Slow and wide. Hits everyone in reach");
    if (item.tool == ToolKind::Shield)
        lines.emplace_back("Goes in the other hand. Right button to block");
    if (item.tool == ToolKind::Staff)
        lines.emplace_back("Left button throws a bolt of aether, for stamina");
    if (item.tool == ToolKind::Bow)
        lines.emplace_back("Hold the right button to draw, release to shoot");
    if (item.armor != ArmorSlot::None)
        lines.push_back("+" + std::to_string(protectionOf(stack)) + " armor");
    if (item.hunger > 0)
        lines.push_back("Restores " + points(static_cast<float>(item.hunger)) + " food");
    if (stack.id == Items::RecallCrystal)
        lines.emplace_back("Hold the right button to return home");
    if (stack.id == Items::WardenHeart)
        lines.emplace_back("Use it to gain 20 health for good");
    if (item.durability > 0)
        lines.push_back("Uses left: " + std::to_string(durabilityOf(stack) - stack.wear) + " / " + std::to_string(durabilityOf(stack)));
    if (const float fuel = fuelSecondsOf(stack.id); fuel > 0.0f)
        lines.push_back("Burns for " + number(fuel) + " s in a furnace");
    return lines;
}
}

#pragma once

#include "engine/render/InterfaceCanvas.hpp"
#include "game/items/ItemModels.hpp"

#include <cstdint>
#include <functional>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

namespace Game {
using Engine::Render::Area;
using Engine::Render::Color;
using Engine::Render::Face;
using Engine::Render::Lettering;

enum class Icon : char32_t {
    Heart = 0xE000,
    Food,
    Shield,
    Bubble,
    Star,
    Gear,
    Play,
    Trash,
    Pencil,
    Skull,
    Check,
    Cross,
    Sword,
    Globe,
    Flame = 0xE010,
    Arrow,
};

enum class UiKey : std::uint8_t { Backspace, Delete, Left, Right, Up, Down, Home, End, Enter, Tab, Escape, Paste };

struct UiInput {
    float x = 0.0f;
    float y = 0.0f;
    bool clicked = false;
    bool held = false;
    bool secondary = false;
    bool shift = false;
    float scroll = 0.0f;
    std::u32string typed;
    std::vector<UiKey> keys;
    std::vector<std::size_t> lettersBefore;
    std::string clipboard;

    bool pressed(UiKey key) const;
};

namespace Palette {
inline const Color kInk = Engine::Render::colorOf(0xeef2f5);
inline const Color kSoft = Engine::Render::colorOf(0xa4b0bc);
inline const Color kFaint = Engine::Render::colorOf(0x6d7985);
inline const Color kGold = Engine::Render::colorOf(0xf3b53f);
inline const Color kCyan = Engine::Render::colorOf(0x46d2f2);
inline const Color kGreen = Engine::Render::colorOf(0x7ed957);
inline const Color kRed = Engine::Render::colorOf(0xe5533d);
inline const Color kPanel = Engine::Render::colorOf(0x0e141b, 0.965f);
inline const Color kWell = Engine::Render::colorOf(0x05080c, 0.62f);
inline const Color kLine = Engine::Render::colorOf(0xffffff, 0.10f);
}

enum class ButtonLook : std::uint8_t { Plain, Primary, Danger, Quiet };

class Ui {
   public:
    explicit Ui(const Engine::Render::Font& font) : canvas(font) {}

    void begin(const UiInput& input, float width, float height, float wantedScale, float seconds);

    float width() const noexcept { return screenWidth; }
    float height() const noexcept { return screenHeight; }
    float scale() const noexcept { return unit; }
    float px(float units) const noexcept { return units * unit; }
    const UiInput& input() const noexcept { return now; }
    float clock() const noexcept { return time; }

    bool hovered(const Area& area) const noexcept { return active && area.contains(now.x, now.y); }
    void setActive(bool on) noexcept { active = on; }

    Lettering style(float units, Color color, Face face = Face::Text, float shadow = 0.0f) const
    {
        return { .face = face, .size = px(units), .color = color, .shadow = shadow };
    }

    bool button(const Area& area,
                std::string_view label,
                ButtonLook look = ButtonLook::Plain,
                bool enabled = true,
                std::optional<Icon> icon = {});
    bool toggle(const Area& area, std::string_view label, bool& value, bool enabled = true);
    bool slider(const Area& area, std::string_view label, float& value, float low, float high, float step, std::string_view shown);
    bool choice(const Area& area, std::string_view label, std::span<const std::string_view> names, std::size_t& value, bool enabled = true);
    bool field(std::string_view id, const Area& area, std::string& text, std::string_view hint, std::size_t most);
    bool pressed(UiKey key) const { return active && now.pressed(key); }
    void focus(std::string_view id);
    bool editing() const noexcept { return !focused.empty(); }
    bool editing(std::string_view id) const noexcept { return focused == id; }
    bool tab(const Area& area, std::string_view label, bool selected);
    bool slot(const Area& area, const ItemStack& stack, bool selected = false);
    void stackLabel(const Area& area, const ItemStack& stack);
    void icon(Icon which, const Area& area, Color color, float from = 0.0f, float to = 1.0f);
    void window(const Area& area, std::string_view title);
    void brackets(const Area& area, float length, Color color);
    void dim(float amount);
    void tooltip(std::vector<std::string> lines) { tip = std::move(lines); }
    void drawTooltip();
    int scrolled(const Area& area, int offset, int total, int shown);
    bool clickSounded() const noexcept { return ticked; }

    Engine::Render::InterfaceCanvas canvas;

   private:
    void press() noexcept { ticked = true; }

    UiInput now;
    float screenWidth = 1280.0f;
    float screenHeight = 720.0f;
    float unit = 1.0f;
    float time = 0.0f;
    bool active = true;
    bool ticked = false;
    std::string focused;
    bool focusSeen = false;
    std::size_t caret = 0;
    std::string dragged;
    std::vector<std::string> tip;
};

std::vector<std::string> describeStack(const ItemStack& stack);
}

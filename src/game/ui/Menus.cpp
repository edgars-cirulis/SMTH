#include "Menus.hpp"

#include "game/Session.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <ctime>
#include <exception>

namespace Game {
namespace {
using Engine::Render::colorOf;
using Engine::Render::faded;
using Kind = MenuResult::Kind;

constexpr std::array<std::string_view, 5> kTips{
    "Torches and lanterns keep monsters from appearing nearby.", "Sleep in a bed to skip the night and to set your home.",
    "Tools work much faster on the blocks they are made for.",   "Feed two animals of one kind and a young one will join them.",
    "The crypt holds treasure, and something that guards it.",
};

constexpr std::array<std::string_view, 3> kModeChoices{ "Survival", "Creative", "Hardcore" };
constexpr std::array<std::string_view, 4> kDifficultyChoices{ "Peaceful", "Easy", "Normal", "Hard" };
constexpr std::array<std::string_view, 3> kKindChoices{ "Normal", "Islands", "Highlands" };
constexpr std::array<std::string_view, 4> kDayChoices{ "10 minutes", "20 minutes", "40 minutes", "60 minutes" };
constexpr std::array<int, 4> kDayMinutes{ 10, 20, 40, 60 };

std::string whenPlayed(std::int64_t moment)
{
    const auto seconds = static_cast<std::int64_t>(std::time(nullptr)) - moment;
    const auto spell = [](std::int64_t count, std::string_view unit) {
        return std::to_string(count) + " " + std::string(unit) + (count == 1 ? "" : "s") + " ago";
    };
    if (moment <= 0)
        return "never played";
    if (seconds < 90)
        return "just now";
    if (seconds < 5400)
        return spell(seconds / 60, "minute");
    if (seconds < 129600)
        return spell(std::max<std::int64_t>(seconds / 3600, 1), "hour");
    return spell(seconds / 86400, "day");
}

std::string playedFor(double seconds)
{
    const int minutes = static_cast<int>(seconds / 60.0);
    return minutes < 60 ? std::to_string(minutes) + " min" : std::to_string(minutes / 60) + " h " + std::to_string(minutes % 60) + " min";
}

std::string modeName(const WorldRules& rules)
{
    if (rules.hardcore)
        return "Hardcore";
    return std::string(kModeChoices[static_cast<std::size_t>(rules.mode)]);
}

std::string percent(float value)
{
    return std::to_string(static_cast<int>(std::lround(value * 100.0f))) + "%";
}

Area centred(const Ui& ui, float width, float height)
{
    return { std::round(0.5f * (ui.width() - ui.px(width))), std::round(0.5f * (ui.height() - ui.px(height))), ui.px(width),
             ui.px(height) };
}
}

void Menus::show(Page wanted)
{
    current = wanted;
    offset = 0;
    if (wanted == Page::Worlds || wanted == Page::Title) {
        refresh();
        chosen = 0;
    }
    if (wanted == Page::Create) {
        draft = {};
        for (int number = 1;
             std::any_of(worlds.begin(), worlds.end(), [this](const WorldEntry& entry) { return entry.rules.name == draft.name; });
             ++number)
            draft.name = "New World " + std::to_string(number + 1);
    }
}

void Menus::backdropShade(Ui& ui) const
{
    const float w = ui.width();
    const float h = ui.height();
    const Color dark{ 0.004f, 0.008f, 0.014f, 0.62f };
    const Color clear{ 0.004f, 0.008f, 0.014f, 0.0f };
    ui.canvas.gradient({ 0, 0, w, 0.42f * h }, faded(dark, 0.55f), clear);
    ui.canvas.gradient({ 0, 0.45f * h, w, 0.55f * h }, clear, dark);
}

void Menus::showProblem(Ui& ui)
{
    const Area box = centred(ui, 460, 180);
    ui.setActive(true);
    ui.dim(0.6f);
    ui.window(box, "Something went wrong");
    float y = box.y + ui.px(82);
    const Lettering text = ui.style(14.5f, Palette::kInk);
    for (const std::string& line : ui.canvas.wrap(problem, text, box.width - ui.px(48))) {
        ui.canvas.letters(box.x + ui.px(24), y, line, text);
        y += ui.px(20);
    }
    if (ui.button({ box.centerX() - ui.px(70), box.bottom() - ui.px(54), ui.px(140), ui.px(36) }, "OK", ButtonLook::Primary) ||
        ui.pressed(UiKey::Enter) || ui.pressed(UiKey::Escape))
        problem.clear();
}

MenuResult Menus::draw(Ui& ui, Session* session, Engine::GraphicsSettings& settings)
{
    const bool blocked = !problem.empty();
    ui.setActive(!blocked);
    MenuResult result;
    switch (current) {
        case Page::None:
            break;
        case Page::Title:
            result = title(ui);
            break;
        case Page::Worlds:
            result = worldList(ui);
            break;
        case Page::Create:
            result = create(ui);
            break;
        case Page::Rename:
            result = rename(ui);
            break;
        case Page::Delete:
            result = confirmDelete(ui);
            break;
        case Page::Options:
            result = options(ui, settings, session != nullptr);
            break;
        case Page::Pause:
            if (session)
                result = pause(ui, *session);
            break;
        case Page::Death:
            if (session)
                result = death(ui, *session);
            break;
        case Page::Goals:
            if (session)
                result = goalList(ui, *session);
            break;
    }
    if (blocked)
        showProblem(ui);
    return result;
}

MenuResult Menus::title(Ui& ui)
{
    MenuResult result;
    backdropShade(ui);
    const float width = ui.px(340);
    const float x = std::round(0.5f * (ui.width() - width));
    const WorldEntry* latest = nullptr;
    for (const WorldEntry& entry : worlds)
        if (entry.playable && !latest)
            latest = &entry;
    const float column = ui.px(latest ? 220.0f : 158.0f);
    float y = std::max(ui.px(130), 0.5f * (ui.height() - column) + ui.px(24));
    ui.canvas.centered(0.5f * ui.width(), y - ui.px(48), "ARKVION", ui.style(68, Palette::kInk, Face::Title, 0.3f));
    if (latest) {
        if (ui.button({ x, y, width, ui.px(52) }, "Continue: " + latest->rules.name, ButtonLook::Primary, true, Icon::Play))
            result = { Kind::Play, latest->folder };
        y += ui.px(62);
    }
    if (ui.button({ x, y, width, ui.px(46) }, "Singleplayer", latest ? ButtonLook::Plain : ButtonLook::Primary, true, Icon::Globe))
        show(Page::Worlds);
    y += ui.px(56);
    if (ui.button({ x, y, width, ui.px(46) }, "Options", ButtonLook::Plain, true, Icon::Gear)) {
        optionsReturn = Page::Title;
        show(Page::Options);
    }
    y += ui.px(56);
    if (ui.button({ x, y, width, ui.px(46) }, "Quit", ButtonLook::Plain, true, Icon::Cross))
        result.kind = Kind::Quit;
    const std::size_t tip = static_cast<std::size_t>(ui.clock() / 9.0f) % kTips.size();
    ui.canvas.centered(0.5f * ui.width(), ui.height() - ui.px(22), kTips[tip],
                       ui.style(13.5f, faded(Palette::kInk, 0.8f), Face::Text, 0.7f));
    return result;
}

MenuResult Menus::worldList(Ui& ui)
{
    MenuResult result;
    ui.dim(0.45f);
    const Area box = centred(ui, 780, 560);
    ui.window(box, "Your Worlds");
    const float left = box.x + ui.px(24);
    const float width = box.width - ui.px(48);
    const float rowHeight = ui.px(78);
    const Area list{ left, box.y + ui.px(66), width, box.height - ui.px(142) };
    const int shown = std::max(1, static_cast<int>(list.height / rowHeight));
    offset = ui.scrolled(list, offset, static_cast<int>(worlds.size()), shown);
    chosen = worlds.empty() ? 0 : std::min(chosen, worlds.size() - 1);
    if (worlds.empty()) {
        ui.canvas.centered(list.centerX(), list.centerY() - ui.px(12), "No worlds yet", ui.style(20, Palette::kInk, Face::Title));
        ui.canvas.centered(list.centerX(), list.centerY() + ui.px(14), "Create one and take your first steps.",
                           ui.style(14, Palette::kSoft));
    }
    for (int i = 0; i < shown && offset + i < static_cast<int>(worlds.size()); ++i) {
        const auto index = static_cast<std::size_t>(offset + i);
        const WorldEntry& entry = worlds[index];
        const Area row{ list.x, list.y + static_cast<float>(i) * rowHeight, list.width - ui.px(14), rowHeight - ui.px(8) };
        const bool over = ui.hovered(row);
        const bool marked = index == chosen;
        ui.canvas.panel(row, ui.px(9), colorOf(marked ? 0x2d3c4a : (over ? 0x24303b : 0x18202a), 0.92f));
        ui.canvas.frame(row, ui.px(9), std::max(1.0f, ui.px(marked ? 1.6f : 1.0f)), marked ? Palette::kGold : Palette::kLine);
        const Area badge{ row.x + ui.px(12), row.y + ui.px(11), ui.px(48), ui.px(48) };
        ui.canvas.panel(badge, ui.px(8), Palette::kWell);
        const ItemId icon = entry.rules.hardcore ? ItemId{ Items::WardenHeart }
                                                 : (entry.rules.mode == GameMode::Creative ? ItemId{ Engine::Voxel::Blocks::StoneBricks }
                                                                                           : ItemId{ Items::IronPickaxe });
        drawItemIcon(ui.canvas, badge.inset(ui.px(5)), icon);
        const float textX = badge.right() + ui.px(14);
        const Lettering name = ui.style(16.5f, Palette::kInk, Face::Title);
        ui.canvas.letters(textX, row.y + ui.px(28), ui.canvas.fitted(entry.rules.name, name, row.width - ui.px(220)), name);
        const std::string details = entry.playable ? modeName(entry.rules) + " · Day " + std::to_string(entry.day) + " · " +
                                                         playedFor(entry.playSeconds) + " · seed " +
                                                         (entry.rules.seedText.empty() ? std::to_string(entry.seed) : entry.rules.seedText)
                                                   : std::string("Made by another version of the game and cannot be opened");
        const Lettering small = ui.style(13, entry.playable ? Palette::kSoft : colorOf(0xff8a75));
        ui.canvas.letters(textX, row.y + ui.px(50), ui.canvas.fitted(details, small, row.width - ui.px(100)), small);
        ui.canvas.rightAligned(row.right() - ui.px(14), row.y + ui.px(28), whenPlayed(entry.lastPlayed), ui.style(12.5f, Palette::kFaint));
        if (over && ui.input().clicked) {
            if (marked && entry.playable)
                result = { Kind::Play, entry.folder };
            chosen = index;
        }
    }
    const float y = box.bottom() - ui.px(58);
    const bool any = !worlds.empty();
    const float gap = ui.px(10);
    const float third = (width - 4.0f * gap) / 5.4f;
    float x = left;
    if (ui.button({ x, y, 1.4f * third, ui.px(40) }, "Play", ButtonLook::Primary, any && worlds[chosen].playable, Icon::Play))
        result = { Kind::Play, worlds[chosen].folder };
    x += 1.4f * third + gap;
    if (ui.button({ x, y, third, ui.px(40) }, "New", ButtonLook::Plain, true, Icon::Star)) {
        show(Page::Create);
        ui.focus("name");
    }
    x += third + gap;
    if (ui.button({ x, y, third, ui.px(40) }, "Rename", ButtonLook::Plain, any, Icon::Pencil)) {
        newName = worlds[chosen].rules.name;
        current = Page::Rename;
        ui.focus("rename");
    }
    x += third + gap;
    if (ui.button({ x, y, third, ui.px(40) }, "Delete", ButtonLook::Danger, any, Icon::Trash))
        current = Page::Delete;
    x += third + gap;
    if (ui.button({ x, y, third, ui.px(40) }, "Back", ButtonLook::Quiet) || ui.pressed(UiKey::Escape))
        show(Page::Title);
    return result;
}

MenuResult Menus::create(Ui& ui)
{
    MenuResult result;
    ui.dim(0.45f);
    const Area box = centred(ui, 780, 560);
    ui.window(box, "Create a World");
    const float left = box.x + ui.px(24);
    const float half = 0.5f * (box.width - ui.px(60));
    const float right = left + half + ui.px(12);
    const float tall = ui.px(40);
    const float step = ui.px(48);
    const Lettering label = ui.style(13, Palette::kSoft);
    float y = box.y + ui.px(84);
    ui.canvas.letters(left, y - ui.px(8), "Name", label);
    ui.canvas.letters(right, y - ui.px(8), "Seed", label);
    ui.field("name", { left, y, half, tall }, draft.name, "New World", 32);
    ui.field("seed", { right, y, half, tall }, draft.seedText, "Empty for a random world", 32);
    if (ui.pressed(UiKey::Tab))
        ui.focus(ui.editing("name") ? "seed" : "name");
    y += ui.px(58);

    std::size_t mode = draft.hardcore ? 2 : static_cast<std::size_t>(draft.mode);
    if (ui.choice({ left, y, half, tall }, "Game mode", kModeChoices, mode)) {
        draft.hardcore = mode == 2;
        draft.mode = mode == 1 ? GameMode::Creative : GameMode::Survival;
        draft.commands = draft.mode == GameMode::Creative;
    }
    std::size_t difficulty = draft.hardcore ? 3 : static_cast<std::size_t>(draft.difficulty);
    if (ui.choice({ right, y, half, tall }, "Difficulty", kDifficultyChoices, difficulty, !draft.hardcore))
        draft.difficulty = static_cast<Difficulty>(difficulty);
    y += step;
    std::size_t kind = static_cast<std::size_t>(draft.kind);
    if (ui.choice({ left, y, half, tall }, "World type", kKindChoices, kind))
        draft.kind = static_cast<WorldKind>(kind);
    std::size_t length =
        static_cast<std::size_t>(std::find(kDayMinutes.begin(), kDayMinutes.end(), draft.dayMinutes) - kDayMinutes.begin()) %
        kDayMinutes.size();
    if (ui.choice({ right, y, half, tall }, "Length of a day", kDayChoices, length))
        draft.dayMinutes = kDayMinutes[length];
    y += ui.px(56);

    constexpr std::array<std::string_view, 3> about{
        "Gather, craft, eat and defend yourself. Reach goals and grow stronger.",
        "Every block for free, flight, and nothing can hurt you.",
        "One life on hard difficulty. When it ends, the world becomes a memory.",
    };
    constexpr std::array<std::string_view, 3> shape{ "Continents, hills and rivers", "Scattered islands in a wide sea",
                                                     "Dry valleys and far more land" };
    ui.canvas.letters(left, y + ui.px(4), about[mode], ui.style(13, Palette::kSoft));
    ui.canvas.rightAligned(box.right() - ui.px(24), y + ui.px(4), shape[kind], ui.style(13, Palette::kFaint));
    y += ui.px(22);

    const bool survival = draft.mode == GameMode::Survival;
    const std::array<std::pair<std::string_view, bool*>, 8> rules{ {
        { "Villages", &draft.villages },
        { "Caves", &draft.caves },
        { "Monsters", &draft.monsters },
        { "Animals", &draft.animals },
        { "Weather", &draft.weather },
        { "Starter kit", &draft.starterKit },
        { "Keep items after death", &draft.keepInventory },
        { "Allow commands", &draft.commands },
    } };
    for (std::size_t i = 0; i < rules.size(); ++i) {
        const bool fits = i < 5 || (i == 5 && survival) || (i == 6 && survival && !draft.hardcore) || (i == 7 && !draft.hardcore);
        bool value = *rules[i].second && fits;
        const Area area{ i % 2 == 0 ? left : right, y + ui.px(46.0f * static_cast<float>(i / 2)), half, ui.px(38) };
        if (ui.toggle(area, rules[i].first, value, fits))
            *rules[i].second = value;
    }
    const float bottom = box.bottom() - ui.px(58);
    if (ui.button({ left, bottom, half, ui.px(42) }, "Create and Play", ButtonLook::Primary, true, Icon::Play) ||
        ui.pressed(UiKey::Enter)) {
        if (draft.name.find_first_not_of(' ') == std::string::npos)
            draft.name = "New World";
        try {
            result = { Kind::Play, library.create(draft) };
        } catch (const std::exception& error) {
            problem = error.what();
        }
    }
    if (ui.button({ right, bottom, half, ui.px(42) }, "Cancel", ButtonLook::Quiet) || ui.pressed(UiKey::Escape))
        show(Page::Worlds);
    return result;
}

MenuResult Menus::rename(Ui& ui)
{
    ui.dim(0.55f);
    const Area box = centred(ui, 440, 200);
    ui.window(box, "Rename World");
    const float left = box.x + ui.px(24);
    const float width = box.width - ui.px(48);
    ui.field("rename", { left, box.y + ui.px(74), width, ui.px(40) }, newName, "Name", 32);
    const bool valid = newName.find_first_not_of(' ') != std::string::npos;
    const float half = 0.5f * (width - ui.px(10));
    const float y = box.bottom() - ui.px(58);
    if ((ui.button({ left, y, half, ui.px(40) }, "Save", ButtonLook::Primary, valid) || (valid && ui.pressed(UiKey::Enter))) &&
        !worlds.empty()) {
        if (!library.rename(worlds[chosen], newName))
            problem = "The world could not be renamed.";
        const std::size_t keep = chosen;
        show(Page::Worlds);
        chosen = keep;
        return {};
    }
    if (ui.button({ left + half + ui.px(10), y, half, ui.px(40) }, "Cancel", ButtonLook::Quiet) || ui.pressed(UiKey::Escape))
        current = Page::Worlds;
    return {};
}

MenuResult Menus::confirmDelete(Ui& ui)
{
    ui.dim(0.55f);
    const Area box = centred(ui, 460, 200);
    ui.window(box, "Delete World?");
    const float left = box.x + ui.px(24);
    const float width = box.width - ui.px(48);
    const Lettering text = ui.style(14.5f, Palette::kInk);
    if (!worlds.empty())
        ui.canvas.letters(left, box.y + ui.px(84),
                          ui.canvas.fitted("“" + worlds[chosen].rules.name + "” will be gone forever.", text, width), text);
    const float half = 0.5f * (width - ui.px(10));
    const float y = box.bottom() - ui.px(58);
    if (ui.button({ left, y, half, ui.px(40) }, "Delete", ButtonLook::Danger, !worlds.empty(), Icon::Trash)) {
        if (!library.remove(worlds[chosen]))
            problem = "The world could not be deleted.";
        show(Page::Worlds);
        return {};
    }
    if (ui.button({ left + half + ui.px(10), y, half, ui.px(40) }, "Keep it", ButtonLook::Primary) || ui.pressed(UiKey::Escape))
        current = Page::Worlds;
    return {};
}

MenuResult Menus::options(Ui& ui, Engine::GraphicsSettings& settings, bool playing)
{
    const Engine::GraphicsSettings before = settings;
    ui.dim(playing ? 0.55f : 0.45f);
    const Area box = centred(ui, 780, 560);
    ui.window(box, "Options");
    const float left = box.x + ui.px(24);
    const float width = box.width - ui.px(48);
    const float half = 0.5f * (width - ui.px(12));
    constexpr std::array<std::string_view, 4> tabs{ "Game", "Video", "Sound", "Controls" };
    const float tabWidth = (width - ui.px(18)) / 4.0f;
    for (std::size_t i = 0; i < tabs.size(); ++i)
        if (ui.tab({ left + static_cast<float>(i) * (tabWidth + ui.px(6)), box.y + ui.px(66), tabWidth, ui.px(32) }, tabs[i],
                   optionsTab == i))
            optionsTab = i;
    const auto cell = [&](int index, float height) {
        return Area{ index % 2 == 0 ? left : left + half + ui.px(12), box.y + ui.px(114.0f + 58.0f * static_cast<float>(index / 2)), half,
                     ui.px(height) };
    };
    constexpr float kTall = 50.0f;
    const auto degrees = [](float value) { return std::to_string(static_cast<int>(std::lround(value))) + "°"; };
    if (optionsTab == 0) {
        ui.slider(cell(0, kTall), "Field of view", settings.fieldOfView, 50.0f, 110.0f, 1.0f, degrees(settings.fieldOfView));
        ui.slider(cell(1, kTall), "Interface size", settings.interfaceScale, 0.0f, 3.0f, 0.25f,
                  settings.interfaceScale <= 0.0f ? "Auto" : percent(settings.interfaceScale));
        ui.slider(cell(2, kTall), "View bobbing", settings.viewBobbing, 0.0f, 1.0f, 0.05f, percent(settings.viewBobbing));
        ui.slider(cell(3, kTall), "Lightning flash", settings.lightningFlash, 0.0f, 1.0f, 0.05f, percent(settings.lightningFlash));
        ui.slider(cell(4, kTall), "Wind strength", settings.windStrength, 0.0f, 2.0f, 0.1f, percent(settings.windStrength));
        std::size_t kind = static_cast<std::size_t>(settings.weather);
        constexpr std::array<std::string_view, 4> weathers{ "Changing", "Always clear", "Always rain", "Always thunder" };
        if (ui.choice(cell(5, kTall), "Weather", weathers, kind))
            settings.weather = static_cast<Engine::WeatherMode>(kind);
    } else if (optionsTab == 1) {
        float distance = static_cast<float>(settings.viewDistanceChunks);
        if (ui.slider(cell(0, kTall), "View distance", distance, 4.0f, 32.0f, 1.0f,
                      std::to_string(settings.viewDistanceChunks) + " chunks"))
            settings.viewDistanceChunks = static_cast<int>(std::lround(distance));
        ui.slider(cell(1, kTall), "Resolution", settings.renderScale, 0.5f, 1.5f, 0.05f, percent(settings.renderScale));
        constexpr std::array<std::string_view, 3> sync{ "On", "Fast", "Off" };
        std::size_t present = static_cast<std::size_t>(settings.presentMode);
        if (ui.choice(cell(2, kTall), "Vertical sync", sync, present))
            settings.presentMode = static_cast<Engine::PresentMode>(present);
        constexpr std::array<std::string_view, 4> smooth{ "Off", "2x", "4x", "8x" };
        constexpr std::array<int, 4> samples{ 1, 2, 4, 8 };
        std::size_t edges =
            static_cast<std::size_t>(std::find(samples.begin(), samples.end(), settings.msaaSamples) - samples.begin()) % samples.size();
        if (ui.choice(cell(3, kTall), "Smooth edges", smooth, edges))
            settings.msaaSamples = samples[edges];
        constexpr std::array<std::string_view, 4> shadowNames{ "Low", "Medium", "High", "Ultra" };
        constexpr std::array<int, 4> shadowSizes{ 1024, 1536, 2048, 4096 };
        std::size_t shadows =
            static_cast<std::size_t>(std::find(shadowSizes.begin(), shadowSizes.end(), settings.shadowResolution) - shadowSizes.begin());
        shadows = std::min<std::size_t>(shadows, shadowSizes.size() - 1);
        if (ui.choice(cell(4, kTall), "Shadows", shadowNames, shadows))
            settings.shadowResolution = shadowSizes[shadows];
        constexpr std::array<std::string_view, 3> beams{ "Off", "Low", "High" };
        std::size_t beam = static_cast<std::size_t>(settings.volumetricLight);
        if (ui.choice(cell(5, kTall), "Sunbeams", beams, beam))
            settings.volumetricLight = static_cast<Engine::VolumetricLight>(beam);
        ui.toggle(cell(6, kTall), "Reflections", settings.reflections);
        ui.toggle(cell(7, kTall), "Glow", settings.bloom);
        ui.toggle(cell(8, kTall), "Steady image", settings.temporalAa);
        ui.toggle(cell(9, kTall), "Full screen", settings.fullscreen);
        ui.slider(cell(10, kTall), "Haze", settings.hazeAmount, 0.0f, 3.0f, 0.1f, percent(settings.hazeAmount));
        ui.toggle(cell(11, kTall), "Lower resolution when slow", settings.dynamicResolution);
    } else if (optionsTab == 2) {
        ui.slider(cell(0, kTall), "Volume", settings.soundVolume, 0.0f, 1.0f, 0.05f, percent(settings.soundVolume));
        ui.slider(cell(1, kTall), "Rain, wind and thunder", settings.weatherVolume, 0.0f, 1.0f, 0.05f, percent(settings.weatherVolume));
    } else {
        ui.slider(cell(0, kTall), "Mouse speed", settings.mouseSensitivity, 0.1f, 3.0f, 0.05f, percent(settings.mouseSensitivity));
        constexpr std::array<std::array<std::string_view, 2>, 18> keys{ {
            { "W A S D", "Move" },
            { "Space", "Jump, swim up" },
            { "Shift", "Sneak" },
            { "Ctrl", "Sprint" },
            { "Left button", "Mine, attack" },
            { "Right button", "Use, place, eat" },
            { "Middle button", "Pick a block" },
            { "E", "Pack and crafting" },
            { "Q", "Drop an item" },
            { "T or /", "Chat and commands" },
            { "J", "Goals" },
            { "C", "Look closer" },
            { "F5", "Change the camera" },
            { "F3", "Show details" },
            { "F6", "Change the weather" },
            { "F11", "Full screen" },
            { "M", "Mute" },
            { "Ctrl+Z / Ctrl+Y", "Undo, redo (creative)" },
        } };
        for (std::size_t i = 0; i < keys.size(); ++i) {
            const float x = i % 2 == 0 ? left : left + half + ui.px(12);
            const float y = box.y + ui.px(190.0f + 32.0f * static_cast<float>(i / 2));
            ui.canvas.letters(x + ui.px(4), y, keys[i][0], ui.style(13.5f, Palette::kGold));
            ui.canvas.letters(x + ui.px(140), y, keys[i][1], ui.style(13.5f, Palette::kInk));
        }
    }
    const float y = box.bottom() - ui.px(56);
    if (ui.button({ box.centerX() - ui.px(110), y, ui.px(220), ui.px(40) }, "Done", ButtonLook::Primary, true, Icon::Check) ||
        ui.pressed(UiKey::Escape)) {
        show(playing ? Page::Pause : optionsReturn);
        return { Kind::SettingsClosed, {} };
    }
    return { settings == before ? Kind::None : Kind::SettingsChanged, {} };
}

MenuResult Menus::pause(Ui& ui, Session& session)
{
    MenuResult result;
    ui.dim(0.52f);
    const float width = ui.px(320);
    const float x = std::round(0.5f * (ui.width() - width));
    float y = std::max(ui.px(48), 0.5f * (ui.height() - ui.px(290)));
    ui.canvas.centered(0.5f * ui.width(), y, session.rules.name, ui.style(20, Palette::kInk, Face::Title, 0.7f));
    y += ui.px(22);
    const std::string details = modeName(session.rules) + " · Day " + std::to_string(session.day) + " · Goals " +
                                std::to_string(session.journal.doneCount()) + "/" + std::to_string(goals().size());
    ui.canvas.centered(0.5f * ui.width(), y, details, ui.style(13.5f, faded(Palette::kInk, 0.88f), Face::Text, 0.8f));
    y += ui.px(20);
    const auto next = [&](float height) {
        const Area area{ x, y, width, ui.px(height) };
        y += ui.px(height + 10.0f);
        return area;
    };
    if (ui.button(next(46), "Back to the Game", ButtonLook::Primary, true, Icon::Play) || ui.pressed(UiKey::Escape))
        result.kind = Kind::Resume;
    if (ui.button(next(42), "Goals", ButtonLook::Plain, true, Icon::Star))
        show(Page::Goals);
    if (ui.button(next(42), "Options", ButtonLook::Plain, true, Icon::Gear)) {
        optionsReturn = Page::Pause;
        show(Page::Options);
    }
    if (ui.button(next(42), "Save and Leave", ButtonLook::Plain, true, Icon::Cross))
        result.kind = Kind::Leave;
    const Statistics& s = session.statistics;
    const std::string first =
        "Played " + playedFor(s.playSeconds) + "   Mined " + std::to_string(s.blocksMined) + "   Placed " + std::to_string(s.blocksPlaced);
    const std::string second = "Crafted " + std::to_string(s.itemsCrafted) + "   Monsters " + std::to_string(s.monstersSlain) +
                               "   Walked " + std::to_string(static_cast<int>(s.distance)) + " m   Deaths " + std::to_string(s.deaths);
    ui.canvas.centered(0.5f * ui.width(), y + ui.px(18), first, ui.style(13, faded(Palette::kInk, 0.82f), Face::Text, 0.8f));
    ui.canvas.centered(0.5f * ui.width(), y + ui.px(38), second, ui.style(13, faded(Palette::kInk, 0.82f), Face::Text, 0.8f));
    return result;
}

MenuResult Menus::death(Ui& ui, Session& session)
{
    MenuResult result;
    ui.canvas.rect(0, 0, ui.width(), ui.height(), colorOf(0x2a0806, 0.62f));
    const float middle = 0.5f * ui.width();
    float y = 0.24f * ui.height();
    const float icon = ui.px(64);
    ui.icon(Icon::Skull, { middle - 0.5f * icon, y, icon, icon }, colorOf(0xf0d8d2));
    y += icon + ui.px(48);
    ui.canvas.centered(middle, y, session.worldLost() ? "The End of " + session.rules.name : "You Died",
                       ui.style(40, Palette::kInk, Face::Title, 0.8f));
    y += ui.px(34);
    ui.canvas.centered(middle, y, session.deathReason, ui.style(16, colorOf(0xf0c0b4), Face::Text, 0.8f));
    y += ui.px(26);
    const std::string note = session.worldLost() ? "You lived for " + std::to_string(session.day) + (session.day == 1 ? " day" : " days") +
                                                       " and reached " + std::to_string(session.journal.doneCount()) + " goals."
                             : session.rules.keepInventory ? "You keep everything you carried."
                                                           : "Your items lie where you fell. They stay for eight minutes.";
    ui.canvas.centered(middle, y, note, ui.style(14, Palette::kSoft, Face::Text, 0.8f));
    y += ui.px(34);
    const float width = ui.px(300);
    if (ui.button({ middle - 0.5f * width, y, width, ui.px(46) }, session.worldLost() ? "Look Around in Creative" : "Rise Again",
                  ButtonLook::Primary, true, Icon::Heart))
        result.kind = Kind::Respawn;
    if (ui.button({ middle - 0.5f * width, y + ui.px(56), width, ui.px(42) }, "Save and Leave"))
        result.kind = Kind::Leave;
    return result;
}

MenuResult Menus::goalList(Ui& ui, const Session& session)
{
    MenuResult result;
    ui.dim(0.55f);
    const Area box = centred(ui, 840, 580);
    ui.window(box, "Goals");
    ui.canvas.rightAligned(box.right() - ui.px(24), box.y + ui.px(38),
                           std::to_string(session.journal.doneCount()) + " of " + std::to_string(goals().size()),
                           ui.style(16, Palette::kGold, Face::Title));
    const float left = box.x + ui.px(24);
    const float width = box.width - ui.px(48);
    const float rowHeight = ui.px(62);
    const Area list{ left, box.y + ui.px(66), width, box.height - ui.px(132) };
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
        ui.canvas.panel(cell, ui.px(8), colorOf(done ? 0x1d3324 : 0x18202a, 0.92f));
        ui.canvas.frame(cell, ui.px(8), std::max(1.0f, ui.px(1.2f)),
                        done ? faded(Palette::kGreen, 0.55f) : (&goal == next ? faded(Palette::kGold, 0.8f) : Palette::kLine));
        drawItemIcon(ui.canvas, { cell.x + ui.px(9), cell.y + ui.px(8), ui.px(38), ui.px(38) }, goal.icon,
                     done || &goal == next ? 1.0f : 0.6f);
        const Lettering title = ui.style(14.5f, done ? Palette::kGreen : Palette::kInk);
        ui.canvas.letters(cell.x + ui.px(58), cell.y + ui.px(22), goal.title, title);
        const Lettering hint = ui.style(12, Palette::kSoft);
        ui.canvas.letters(cell.x + ui.px(58), cell.y + ui.px(41), ui.canvas.fitted(goal.hint, hint, cell.width - ui.px(70)), hint);
        if (done)
            ui.icon(Icon::Check, { cell.right() - ui.px(26), cell.y + ui.px(10), ui.px(14), ui.px(14) }, Palette::kGreen);
        else if (ui.hovered(cell))
            ui.tooltip({ std::string(goal.title), std::string(goal.hint), "+" + std::to_string(goal.experience) + " experience" });
    }
    if (ui.button({ box.centerX() - ui.px(110), box.bottom() - ui.px(54), ui.px(220), ui.px(40) }, "Back to the Game",
                  ButtonLook::Primary) ||
        ui.pressed(UiKey::Escape))
        result.kind = Kind::Resume;
    return result;
}

void drawLoading(Ui& ui, std::string_view name, float share)
{
    ui.canvas.gradient({ 0, 0, ui.width(), ui.height() }, colorOf(0x0b1118), colorOf(0x04070a));
    const float middle = 0.47f * ui.height();
    ui.canvas.centered(0.5f * ui.width(), middle, name, ui.style(24, Palette::kInk, Face::Title));
    const Area bar{ 0.5f * ui.width() - ui.px(170), middle + ui.px(24), ui.px(340), ui.px(6) };
    ui.canvas.panel(bar, ui.px(3), colorOf(0xffffff, 0.10f));
    ui.canvas.panel({ bar.x, bar.y, std::max(bar.width * std::clamp(share, 0.0f, 1.0f), bar.height), bar.height }, ui.px(3),
                    Palette::kGold);
    const std::size_t tip = (std::hash<std::string_view>{}(name) + kTips.size()) % kTips.size();
    ui.canvas.centered(0.5f * ui.width(), ui.height() - ui.px(40), kTips[tip], ui.style(14, Palette::kSoft));
}
}

#include "App.hpp"

#include "chat/Commands.hpp"
#include "engine/core/Log.hpp"

#include <GLFW/glfw3.h>

#include <algorithm>
#include <cmath>
#include <exception>

namespace Game {
namespace {
constexpr const char* kSettingsFile = "settings.ini";
constexpr const char* kLegacySaveFile = "world.sav";
constexpr float kHintSeconds = 14.0f;
constexpr float kLongestSettling = 14.0f;
constexpr float kShortestSettling = 0.35f;
constexpr int kSettledRadius = 7;
constexpr std::size_t kSettledJobs = 4;
constexpr float kChunksPerColumn = 5.0f;
constexpr float kScrubHoursPerSecond = 3.0f;
constexpr float kLongestStep = 0.25f;

bool needsNewRenderer(Engine::GraphicsSettings a, const Engine::GraphicsSettings& b)
{
    a.presentMode = b.presentMode;
    a.weather = b.weather;
    a.windStrength = b.windStrength;
    a.lightningFlash = b.lightningFlash;
    a.viewBobbing = b.viewBobbing;
    a.soundVolume = b.soundVolume;
    a.weatherVolume = b.weatherVolume;
    a.fieldOfView = b.fieldOfView;
    a.mouseSensitivity = b.mouseSensitivity;
    a.interfaceScale = b.interfaceScale;
    a.fullscreen = b.fullscreen;
    a.caveCulling = b.caveCulling;
    return !(a == b);
}

std::optional<UiKey> interfaceKey(int key, bool control)
{
    switch (key) {
        case GLFW_KEY_BACKSPACE:
            return UiKey::Backspace;
        case GLFW_KEY_DELETE:
            return UiKey::Delete;
        case GLFW_KEY_LEFT:
            return UiKey::Left;
        case GLFW_KEY_RIGHT:
            return UiKey::Right;
        case GLFW_KEY_UP:
            return UiKey::Up;
        case GLFW_KEY_DOWN:
            return UiKey::Down;
        case GLFW_KEY_HOME:
            return UiKey::Home;
        case GLFW_KEY_END:
            return UiKey::End;
        case GLFW_KEY_ENTER:
        case GLFW_KEY_KP_ENTER:
            return UiKey::Enter;
        case GLFW_KEY_TAB:
            return UiKey::Tab;
        case GLFW_KEY_ESCAPE:
            return UiKey::Escape;
        case GLFW_KEY_V:
            return control ? std::optional(UiKey::Paste) : std::nullopt;
        default:
            return std::nullopt;
    }
}
}

Engine::GraphicsSettings App::readSettings()
{
    const Engine::SettingsParseResult result = Engine::loadSettingsFile(kSettingsFile);
    for (const std::string& warning : result.warnings)
        Engine::logWarning("{}", warning);
    return result.settings;
}

App::App()
{
    window.setFullscreen(settings.fullscreen);
    library.adoptLegacyFile(kLegacySaveFile);
    input.setMenuOpen(true);
    backdrop.raise(world);
    buildRenderer();
    menus.show(Page::Title);
    beginSettling("Welcome");
}

App::~App()
{
    session.reset();
}

void App::buildRenderer()
{
    renderer.reset();
    world.remeshAll();
    renderer.emplace(vulkan, world, settings, font);
    builtSettings = settings;
}

void App::beginSettling(std::string title)
{
    settling = Settling{ .title = std::move(title) };
}

void App::enterWorld(const std::filesystem::path& folder)
{
    session.reset();
    try {
        session = std::make_unique<Session>(world, folder, settings);
        menus.show(Page::None);
        hintSeconds = kHintSeconds;
        timePaused = false;
        beginSettling(session->rules.name);
    } catch (const std::exception& problem) {
        Engine::logWarning("{}: {}", folder.string(), problem.what());
        session.reset();
        backdrop.raise(world);
        menus.show(Page::Worlds);
        menus.message(problem.what());
        beginSettling("Welcome");
    }
    renderer->worldChanged();
}

void App::leaveWorld()
{
    pack = {};
    journal.close();
    chat = {};
    session.reset();
    backdrop.raise(world);
    renderer->worldChanged();
    menus.show(Page::Title);
    beginSettling("Saved");
}

void App::settle(float seconds)
{
    settling->seconds += seconds;
    const Engine::Voxel::ChunkManager::StreamArea area = world.streamArea();
    const int radius = std::min(kSettledRadius, area.radius);
    int loaded = 0;
    for (int z = -radius; z <= radius; ++z)
        for (int x = -radius; x <= radius; ++x)
            loaded += world.isColumnLoaded(area.center.x + x, area.center.z + z) ? 1 : 0;
    const int wanted = (2 * radius + 1) * (2 * radius + 1);
    const std::size_t dirty = world.unmeshedWithin(radius);
    const float columns = static_cast<float>(loaded) / static_cast<float>(wanted);
    const float meshes = 1.0f - std::min(1.0f, static_cast<float>(dirty) / (kChunksPerColumn * static_cast<float>(wanted)));
    settling->share = std::max(settling->share, 0.1f + 0.4f * columns + 0.5f * columns * meshes);
    const bool ready = loaded == wanted && dirty <= kSettledJobs;
    if ((ready && settling->seconds > kShortestSettling) || settling->seconds > kLongestSettling)
        settling.reset();
}

bool App::menuOpen() const
{
    return settling || pendingWorld || menus.page() != Page::None || pack.isOpen() || journal.isOpen() || chat.open;
}

bool App::mayChangeWorld() const
{
    return session && (session->creative() || session->rules.commands);
}

void App::openChat(std::string text)
{
    chat = {};
    chat.open = true;
    chat.text = std::move(text);
    chat.options = completeCommand(*session, chat.text);
    ui.focus("chat");
}

void App::handleGameKey(int key)
{
    switch (key) {
        case GLFW_KEY_ESCAPE:
            menus.show(Page::Pause);
            break;
        case GLFW_KEY_E:
            pack.open({ Station::Pack, {} });
            break;
        case GLFW_KEY_T:
        case GLFW_KEY_ENTER:
            openChat("");
            break;
        case GLFW_KEY_SLASH:
            openChat("/");
            break;
        case GLFW_KEY_J:
            journal.open(BookPage::Goals);
            break;
        case GLFW_KEY_K:
            journal.open(BookPage::Skills);
            break;
        case GLFW_KEY_F5:
            session->cameraMode = static_cast<CameraMode>((static_cast<int>(session->cameraMode) + 1) % 3);
            break;
        case GLFW_KEY_F6:
            if (mayChangeWorld())
                session->weather.cycleMode();
            break;
        case GLFW_KEY_P:
            if (mayChangeWorld()) {
                session->rules.daylightCycle = !session->rules.daylightCycle;
                session->chat.say(session->rules.daylightCycle ? "Time moves on." : "Time stands still.");
            }
            break;
        default:
            break;
    }
}

void App::handleKeys(float seconds)
{
    swallowTyped = false;
    const bool playing = session && !menuOpen();
    for (const Engine::Platform::KeyEvent& press : input.keysPressed()) {
        if (press.repeated)
            continue;
        switch (press.key) {
            case GLFW_KEY_F3:
                showOverlay = !showOverlay;
                break;
            case GLFW_KEY_F11:
                settings.fullscreen = !settings.fullscreen;
                window.setFullscreen(settings.fullscreen);
                Engine::saveSettingsFile(kSettingsFile, settings);
                break;
            case GLFW_KEY_M:
                if (!chat.open && !pack.isOpen() && (playing || !session) && menus.page() != Page::Create && menus.page() != Page::Rename)
                    audio.toggleMuted();
                break;
            case GLFW_KEY_F8:
                if (session)
                    session->debugView = static_cast<Engine::Render::DebugView>((static_cast<unsigned>(session->debugView) + 1u) % 3u);
                break;
            case GLFW_KEY_F9:
                if (session)
                    session->caveCulling = !session->caveCulling;
                break;
            default:
                if (playing && !menuOpen()) {
                    handleGameKey(press.key);
                    swallowTyped = menuOpen();
                }
                break;
        }
    }
    if (playing && !input.windowFocused() && !menuOpen())
        menus.show(Page::Pause);
    if (playing && mayChangeWorld()) {
        const float scrub = (input.keyDown(GLFW_KEY_RIGHT_BRACKET) ? 1.0f : 0.0f) - (input.keyDown(GLFW_KEY_LEFT_BRACKET) ? 1.0f : 0.0f);
        session->timeOfDayHours = std::fmod(session->timeOfDayHours + scrub * seconds * kScrubHoursPerSecond + 24.0f, 24.0f);
    }
    hintSeconds = std::max(0.0f, hintSeconds - (playing ? seconds : 0.0f));
}

Controls App::readControls() const
{
    Controls controls;
    if (!input.mouseCaptured())
        return controls;
    const bool control = input.keyDown(GLFW_KEY_LEFT_CONTROL) || input.keyDown(GLFW_KEY_RIGHT_CONTROL);
    controls.move = { .forward = input.keyDown(GLFW_KEY_W),
                      .back = input.keyDown(GLFW_KEY_S),
                      .left = input.keyDown(GLFW_KEY_A),
                      .right = input.keyDown(GLFW_KEY_D),
                      .jump = input.keyDown(GLFW_KEY_SPACE),
                      .sneak = input.keyDown(GLFW_KEY_LEFT_SHIFT) || input.keyDown(GLFW_KEY_RIGHT_SHIFT),
                      .sprint = control };
    controls.lookX = input.mouseDx() * static_cast<double>(settings.mouseSensitivity);
    controls.lookY = input.mouseDy() * static_cast<double>(settings.mouseSensitivity);
    controls.primaryClicked = input.primaryClicked();
    controls.primaryHeld = input.primaryHeld();
    controls.secondaryClicked = input.secondaryClicked();
    controls.secondaryHeld = input.secondaryHeld();
    controls.middleClicked = input.middleClicked();
    controls.zoom = input.keyDown(GLFW_KEY_C);
    controls.scroll = static_cast<int>(std::lround(input.scrollNotches()));
    for (const Engine::Platform::KeyEvent& press : input.keysPressed()) {
        const int key = press.key;
        if (key >= GLFW_KEY_1 && key <= GLFW_KEY_9)
            controls.slot = static_cast<std::size_t>(key - GLFW_KEY_1);
        controls.dropOne |= key == GLFW_KEY_Q;
        controls.dodge |= key == GLFW_KEY_F && !press.repeated;
        controls.undo |= control && key == GLFW_KEY_Z;
        controls.redo |= control && key == GLFW_KEY_Y;
    }
    controls.dropAll = controls.dropOne && control;
    return controls;
}

UiInput App::readInterface() const
{
    UiInput out;
    out.x = static_cast<float>(input.cursorX());
    out.y = static_cast<float>(input.cursorY());
    out.clicked = input.primaryClicked();
    out.held = input.primaryHeld();
    out.secondary = input.secondaryClicked();
    out.shift = input.keyDown(GLFW_KEY_LEFT_SHIFT) || input.keyDown(GLFW_KEY_RIGHT_SHIFT);
    out.scroll = static_cast<float>(input.scrollNotches());
    if (swallowTyped)
        return out;
    out.typed = input.typed();
    const bool control = input.keyDown(GLFW_KEY_LEFT_CONTROL) || input.keyDown(GLFW_KEY_RIGHT_CONTROL);
    for (const Engine::Platform::KeyEvent& press : input.keysPressed()) {
        const std::optional<UiKey> known = interfaceKey(press.key, control);
        if (!known || (press.repeated && (*known == UiKey::Enter || *known == UiKey::Escape || *known == UiKey::Tab)))
            continue;
        out.keys.push_back(*known);
        out.lettersBefore.push_back(press.lettersBefore);
    }
    if (out.pressed(UiKey::Paste))
        out.clipboard = input.clipboard();
    return out;
}

void App::chatKeys(Ui& screen)
{
    const Area entry{ screen.px(14), screen.height() - screen.px(48), screen.width() - screen.px(28), screen.px(34) };
    const auto complete = [this] {
        const std::size_t word = chat.text.rfind(' ');
        const std::size_t keep = word == std::string::npos ? (chat.text.starts_with('/') ? 1 : 0) : word + 1;
        chat.text = chat.text.substr(0, keep) + chat.options[chat.option];
        ui.focus("chat");
    };
    for (const UiKey key : screen.input().keys) {
        if (key == UiKey::Escape) {
            chat = {};
            return;
        }
        if (key == UiKey::Enter) {
            const std::string text = chat.text;
            chat = {};
            session->enterChat(text);
            return;
        }
        if (key == UiKey::Up || key == UiKey::Down) {
            chat.text = session->chat.recall(key == UiKey::Up ? -1 : 1, chat.text);
            chat.options.clear();
            chat.completing = false;
            screen.focus("chat");
        }
        if (key == UiKey::Tab && !chat.options.empty()) {
            chat.option = chat.completing ? (chat.option + 1) % chat.options.size() : 0;
            chat.completing = true;
            complete();
        }
    }
    if (screen.field("chat", entry, chat.text, "Say something, or type / for commands", 200)) {
        chat.options = completeCommand(*session, chat.text);
        chat.option = 0;
        chat.completing = false;
    }
}

void App::applyLiveSettings()
{
    vulkan.setPresentMode(settings.presentMode);
    window.setFullscreen(settings.fullscreen);
    audio.setLevels({ .all = settings.soundVolume, .weather = settings.weatherVolume });
}

void App::follow(const MenuResult& result)
{
    using Kind = MenuResult::Kind;
    switch (result.kind) {
        case Kind::None:
            break;
        case Kind::Play:
            pendingWorld = result.folder;
            pendingShown = false;
            break;
        case Kind::Leave:
            leaveWorld();
            break;
        case Kind::Quit:
            quitting = true;
            break;
        case Kind::Resume:
            menus.show(Page::None);
            break;
        case Kind::Journal:
            menus.show(Page::None);
            journal.open(BookPage::Skills);
            break;
        case Kind::Respawn:
            session->respawn();
            menus.show(Page::None);
            break;
        case Kind::SettingsChanged:
            applyLiveSettings();
            break;
        case Kind::SettingsClosed:
            applyLiveSettings();
            if (!Engine::saveSettingsFile(kSettingsFile, settings))
                Engine::logWarning("The settings could not be saved to {}", kSettingsFile);
            if (session)
                session->applySettings(settings);
            if (needsNewRenderer(builtSettings, settings)) {
                buildRenderer();
                beginSettling("Applying your settings");
            }
            break;
    }
}

void App::drawInterface(float seconds)
{
    const VkExtent2D extent = vulkan.extent();
    const auto begin = [&](const UiInput& hands, float passed) {
        ui.begin(hands, static_cast<float>(extent.width), static_cast<float>(extent.height), settings.interfaceScale, passed);
    };
    const auto cover = [this] { drawLoading(ui, settling ? settling->title : "Opening the world…", settling ? settling->share : 0.05f); };
    begin(readInterface(), seconds);
    if (pendingWorld || settling) {
        cover();
        return;
    }
    MenuResult result;
    if (session) {
        const bool covered = menus.page() != Page::None && menus.page() != Page::Death;
        if (!covered)
            drawHud(ui, *session,
                    { .hint = hintSeconds > 0.0f && !showOverlay && !pack.isOpen() && !journal.isOpen(),
                      .details = showOverlay || pack.isOpen() || journal.isOpen(),
                      .chatting = chat.open });
        if (pack.isOpen())
            pack.update(ui, *session);
        if (journal.isOpen())
            journal.update(ui, *session);
        if (const std::optional<CharacterTab> tab = pack.takeTabWish()) {
            pack.close(*session);
            journal.open(static_cast<BookPage>(*tab));
        }
        if (journal.takePackWish())
            pack.open({ Station::Pack, {} });
        if (chat.open)
            chatKeys(ui);
        if (!covered && !pack.isOpen() && !journal.isOpen())
            drawChat(ui, *session, chat);
        if (session->dead() && menus.page() == Page::None && !chat.open)
            menus.show(Page::Death);
    }
    result = menus.draw(ui, session.get(), settings);
    if (session && !session->dead())
        drawNotices(ui, *session);
    ui.drawTooltip();
    if (Soundscape* scene = audio.scene(); scene && ui.clickSounded())
        scene->beside(Engine::Audio::Cue::Tick, 0.6f);
    follow(result);
    if (settling) {
        begin({}, 0.0f);
        cover();
    }
}

Engine::Render::OverlayRequest App::diagnostics() const
{
    const Controls keys = readControls();
    const Player& player = session->player;
    return { .frames = frameStats,
             .player = { .position = player.pose().position,
                         .horizontalSpeed = player.horizontalSpeed(),
                         .verticalSpeed = player.verticalSpeed(),
                         .grounded = player.grounded(),
                         .inputFocused = input.windowFocused(),
                         .mouseCaptured = input.mouseCaptured(),
                         .keyForward = keys.move.forward,
                         .keyLeft = keys.move.left,
                         .keyBack = keys.move.back,
                         .keyRight = keys.move.right,
                         .keyJump = keys.move.jump,
                         .keySneak = keys.move.sneak,
                         .keySprint = keys.move.sprint,
                         .flying = player.flying(),
                         .sneaking = player.sneaking(),
                         .sprinting = player.sprinting(),
                         .cameraName = session->cameraMode == CameraMode::FirstPerson
                                           ? "FIRST PERSON"
                                           : (session->cameraMode == CameraMode::ThirdPersonBack ? "THIRD BACK" : "THIRD FRONT"),
                         .timeOfDayHours = session->timeOfDayHours,
                         .weatherMode = session->weather.mode(),
                         .weather = session->weather.state(),
                         .strikeCount = session->weather.strikeCount(),
                         .soundState = !audio.available() ? "NONE" : (audio.isMuted() ? "OFF" : "ON"),
                         .creatures = session->creatures.all().size() } };
}

Engine::Render::RenderScene App::buildScene(float timeSeconds)
{
    const VkExtent2D extent = vulkan.extent();
    const float aspect = extent.height > 0 ? float(extent.width) / float(extent.height) : 1.0f;
    Engine::Render::RenderScene scene =
        session
            ? session->scene(
                  aspect, timeSeconds,
                  { .viewBobbing = settings.viewBobbing, .lightningFlash = settings.lightningFlash, .fieldOfView = settings.fieldOfView })
            : backdrop.scene(aspect, timeSeconds, settings.lightningFlash);
    if (session && menuOpen())
        scene.target.reset();
    if (session && showOverlay && !settling && !pendingWorld)
        scene.overlay = diagnostics();
    scene.covered = settling.has_value();
    scene.screen = ui.canvas.vertices();
    return scene;
}

void App::run()
{
    using Clock = std::chrono::steady_clock;
    const Clock::time_point start = Clock::now();
    Clock::time_point previous = start;
    while (!window.shouldClose() && !quitting) {
        window.pollEvents();
        const Clock::time_point now = Clock::now();
        const float seconds = std::max(std::chrono::duration<float>(now - previous).count(), 0.0f);
        const float step = std::min(seconds, kLongestStep);
        previous = now;
        frameStats.add(seconds);

        if (pendingWorld && pendingShown) {
            const std::filesystem::path folder = *pendingWorld;
            pendingWorld.reset();
            enterWorld(folder);
        }
        input.setMenuOpen(menuOpen());
        input.update();
        handleKeys(step);

        Soundscape* sound = audio.scene();
        if (settling)
            settle(step);
        if (session) {
            const bool paused =
                settling || pendingWorld || menus.page() == Page::Pause || menus.page() == Page::Options || journal.isOpen();
            if (paused)
                session->updateIdle(step, sound);
            else
                session->update(step, menuOpen() ? Controls{} : readControls(), sound);
            if (const OpenStation wanted = session->takeStation(); wanted.kind != Station::None && !menuOpen())
                pack.open(wanted);
            if (const BookPage page = session->takePage(); page != BookPage::None && !menuOpen())
                journal.open(page);
        } else {
            backdrop.update(step);
        }
        if (pack.isOpen())
            for (const Engine::Platform::KeyEvent& press : input.keysPressed())
                if (!press.repeated && !swallowTyped && (press.key == GLFW_KEY_ESCAPE || (press.key == GLFW_KEY_E && !ui.editing())))
                    pack.close(*session);
        if (journal.isOpen())
            for (const Engine::Platform::KeyEvent& press : input.keysPressed())
                if (!press.repeated && !swallowTyped && (press.key == GLFW_KEY_J || press.key == GLFW_KEY_K || press.key == GLFW_KEY_E))
                    journal.close();

        vulkan.updateSwapchain();
        drawInterface(step);
        renderer->drawFrame(buildScene(std::chrono::duration<float>(now - start).count()));
        pendingShown = pendingWorld.has_value();
    }
    session.reset();
}
}

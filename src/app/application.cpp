#include "app/application.h"
#include "app/touch_routing.h"
#include "generator/random_level.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "level/altar.h"
#include "render/renderer.h"
#include "ui/diagnostics.h"
#include "ui/display_location.h"
#include "ui/loading_indicator.h"
#include <algorithm>
#include <exception>
#include <stdexcept>
#include <string>
#include <utility>

namespace vt
{
namespace
{
template <typename... Ts> struct Overloaded : Ts...
{
    using Ts::operator()...;
};
template <typename... Ts> Overloaded(Ts...) -> Overloaded<Ts...>;

#ifdef __ANDROID__
// Two 60 Hz VSync intervals. Avoids alternating 16.7 / 33.3 ms judder under FIFO present mode
// while frames run 19-28 ms.
constexpr unsigned frameRateLimit = 30;
#else
constexpr unsigned frameRateLimit = 0;
#endif
constexpr unsigned smokeFrames = 240;
constexpr unsigned skySmokeFrames = 480;
constexpr float skySmokeFrameRate = 60;                      // The sky moves alike in every short run.
constexpr float shortestFrame = .0001f, longestFrame = .05f; // Seconds passed on to the game.
constexpr Uint32 idleMilliseconds = 100;

std::optional<RendererChecks> prepareChecks(const LaunchOptions& options, Renderer& renderer)
{
    if (options.mode != LaunchMode::RendererChecks)
        return {};
    // A shutdown before the first start must be harmless.
    renderer.shutdown();
    if (!options.captureDirectory.empty())
    {
        if (!SDL_CreateDirectory(options.captureDirectory.c_str()))
            throw std::runtime_error(SDL_GetError());
        renderer.enableFrameCapture();
    }
    return RendererChecks(options.captureDirectory);
}

float toSeconds(Uint64 ns)
{
    return float(double(ns) / SDL_NS_PER_SECOND);
}

// Covers the part of the window free of notches and system bars.
void placeControlsWindow(SDL_Window* window)
{
    SDL_Rect safe{};
    if (SDL_GetWindowSafeArea(window, &safe) && safe.w > 0 && safe.h > 0)
    {
        ImGui::SetNextWindowPos(ImVec2(float(safe.x), float(safe.y)));
        ImGui::SetNextWindowSize(ImVec2(float(safe.w), float(safe.h)));
        return;
    }
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::SetNextWindowPos(viewport->WorkPos);
    ImGui::SetNextWindowSize(viewport->WorkSize);
}

// A manually selected glass view can be previewed with a stick, mouse or keyboard.
glm::vec2 viewingTilt(const InputFrame& input, const WorldFrame& visible)
{
    return usesMotion(input.source) ? glm::vec2(input.physicalTilt.right, input.physicalTilt.forward)
                                    : visible.tiltRadians;
}

// Hides everything drawn before it.
void coverWindow()
{
    const ImGuiViewport* viewport = ImGui::GetMainViewport();
    ImGui::GetForegroundDrawList()->AddRectFilled(
        viewport->Pos, {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y},
        IM_COL32(10, 16, 26, 255));
}

// These modes show a posed world instead of a run.
bool posesWorld(LaunchMode mode)
{
    return mode == LaunchMode::MarkerPreview || mode == LaunchMode::RendererChecks ||
           mode == LaunchMode::BudgetProfile;
}

LevelDefinition firstLevel(LaunchMode mode)
{
    switch (mode)
    {
    case LaunchMode::MarkerPreview:
    case LaunchMode::RendererChecks:
        return makePrototypeLevel();
    case LaunchMode::BudgetProfile:
        return makeRandomLevel(BudgetProfile::seed);
    case LaunchMode::Game: // The loader builds the first maze.
    case LaunchMode::SkyPreview:
        break;
    }
    return {};
}

MenuSettings startSettings(const LaunchOptions& options)
{
    MenuSettings settings;
    settings.showMeasurements = options.showMeasurements;
    settings.wireframe = options.wireframe;
    return settings;
}
} // namespace

Application::Application(SDL_Window* window, const LaunchOptions& options, Renderer& renderer)
    : window_(window), options_(options), checks_(prepareChecks(options, renderer)),
      touchPresent_(hasDirectTouch()), menu_(startSettings(options)), limiter_(frameRateLimit),
      renderer_(renderer), rendererHost_(window, renderer), session_(firstLevel(options.mode)),
      defaultPhysics_(session_.level().physics)
{
    if (options_.mode == LaunchMode::Game)
        loader_.start(session_.simulation(), defaultPhysics_, SDL_rand_bits());
    loadingFirstBoard_ = loader_.loading();
}

bool Application::run()
{
    lastFrameNs_ = SDL_GetTicksNS();
    while (running_)
    {
        handleEvents();
        if (running_)
            runFrame();
    }
    if (checks_ && !checks_->finished())
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Renderer checks interrupted at frame %s",
                     checks_->frameName().c_str());
        return false;
    }
    return true;
}

void Application::handleEvents()
{
    suppressLift_ = background_ || loader_.loading() || !rendererHost_.active();
    SDL_Event event;
    while (SDL_PollEvent(&event))
        handleEvent(event);
}

void Application::handleEvent(const SDL_Event& event)
{
    forwardEvent(event);

    if (event.type >= SDL_EVENT_DISPLAY_FIRST && event.type <= SDL_EVENT_DISPLAY_LAST)
    {
        nextDisplayCheck_ = 0;
        zoom_.endPinch();
        return;
    }
    switch (event.type)
    {
    case SDL_EVENT_FINGER_DOWN:
    case SDL_EVENT_FINGER_UP:
    case SDL_EVENT_FINGER_MOTION:
    case SDL_EVENT_FINGER_CANCELED:
        handleTouch(event.tfinger);
        break;
    case SDL_EVENT_KEY_DOWN:
        handleKey(event.key);
        break;

    case SDL_EVENT_WINDOW_DISPLAY_CHANGED:
        nextDisplayCheck_ = 0;
        zoom_.endPinch();
        break;
    case SDL_EVENT_WINDOW_RESIZED:
    case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
    case SDL_EVENT_WINDOW_SAFE_AREA_CHANGED:
        zoom_.endPinch();
        break;
    case SDL_EVENT_WINDOW_FOCUS_LOST:
    case SDL_EVENT_WINDOW_MINIMIZED:
        interruptPlay();
        break;

    case SDL_EVENT_GAMEPAD_ADDED:
    case SDL_EVENT_GAMEPAD_REMAPPED:
        menu_.devicesChanged();
        break;
    case SDL_EVENT_GAMEPAD_REMOVED:
        menu_.devicesChanged();
        interruptPlay();
        break;
    case SDL_EVENT_MOUSE_REMOVED:
    case SDL_EVENT_KEYBOARD_REMOVED:
        suppressLift_ = true;
        break;

    case SDL_EVENT_WILL_ENTER_BACKGROUND:
    case SDL_EVENT_DID_ENTER_BACKGROUND:
        enterBackground();
        break;
    case SDL_EVENT_DID_ENTER_FOREGROUND:
        nextDisplayCheck_ = 0;
        zoom_.endPinch();
        background_ = false;
        lastFrameNs_ = SDL_GetTicksNS();
        break;

    case SDL_EVENT_QUIT:
    case SDL_EVENT_WINDOW_CLOSE_REQUESTED:
        running_ = false;
        break;
    default:
        break;
    }
}

void Application::forwardEvent(const SDL_Event& event)
{
    // SDL also synthesizes mouse events for the first touch. While the menu is closed, handleTouch()
    // serves all the fingers alike, so ImGui must not see down/up/motion a second time.
    const bool mouseDown = event.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
    const bool mouseUp = event.type == SDL_EVENT_MOUSE_BUTTON_UP;
    const bool mouseMotion = event.type == SDL_EVENT_MOUSE_MOTION;
    const bool fieldPress = mouseDown && menu_.touchOnField({event.button.x, event.button.y});
    const bool finger = (mouseDown || mouseUp) ? event.button.which == SDL_TOUCH_MOUSEID
                        : mouseMotion          ? event.motion.which == SDL_TOUCH_MOUSEID
                                               : false;
    const bool servedAsTouch = finger && !menu_.open() && (!mouseDown || fieldPress || takesTouch());
    if (rendererHost_.active() && !servedAsTouch)
        ImGui_ImplSDL3_ProcessEvent(&event);
    // A click starting on the HUD stays there even if the pointer moves before poll().
    if (!mouseDown || fieldPress)
        input_.onEvent(event);
}

bool Application::takesTouch() const
{
    return rendererHost_.active() && !background_ && focused();
}

void Application::handleTouch(const SDL_TouchFingerEvent& touch)
{
    if (!takesTouch())
        return;
    if (touch.type == SDL_EVENT_FINGER_DOWN &&
        SDL_GetTouchDeviceType(touch.touchID) == SDL_TOUCH_DEVICE_DIRECT)
        touchPresent_ = true;
    routeBoardTouch(zoom_.pinch(), touch, window_, menu_);
}

void Application::handleKey(const SDL_KeyboardEvent& key)
{
    if (options_.mode == LaunchMode::SkyPreview && (key.key == SDLK_ESCAPE || key.key == SDLK_AC_BACK))
        running_ = false;
    if (key.key == SDLK_AC_BACK && !key.repeat && !loader_.loading())
    {
        menu_.toggle();
        interruptPlay();
    }
}

Application::PlayPhase Application::phase() const
{
    if (background_ || (SDL_GetWindowFlags(window_) & SDL_WINDOW_MINIMIZED))
        return PlayPhase::Suspended;
    if (loader_.loading())
        return PlayPhase::Loading;
    return menu_.open() ? PlayPhase::Paused : PlayPhase::Playing;
}

void Application::holdPlay()
{
    session_.hold();
    haptics_.stop();
}

void Application::interruptPlay()
{
    holdPlay();
    input_.discardPending();
    menu_.forgetTouches();
    rightDrag_ = RightDragOwner::None;
    zoom_.endPinch();
    suppressLift_ = true;
    frameTimings_.reset();
}

void Application::enterBackground()
{
    interruptPlay();
    background_ = true;
#ifdef __ANDROID__
    if (rendererHost_.active())
    {
        rendererHost_.suspend();
        SDL_Log("Vulkan suspended");
    }
#endif
}

void Application::runFrame()
{
    const Uint64 now = SDL_GetTicksNS();
    float seconds = std::clamp(float(now - lastFrameNs_) * 1e-9f, shortestFrame, longestFrame);
    lastFrameNs_ = now;

    if (phase() == PlayPhase::Suspended)
    {
        idle();
        return;
    }
    if (!rendererHost_.active() || rendererHost_.lost() || phase() == PlayPhase::Loading)
        interruptPlay();
    if (!prepareRenderer())
        return;
    if (!renderer_.boardReady())
    {
        drawStartupFrame();
        return;
    }
    if (options_.mode == LaunchMode::SkyPreview)
    {
        drawSkyFrame(now);
        return;
    }
    if (phase() == PlayPhase::Loading)
    {
        if (!loader_.ready())
        {
            drawLoadingFrame(now);
            return;
        }
        if (adoptLoadedBoard())
            seconds = 0;
    }
    switch (options_.mode)
    {
    case LaunchMode::RendererChecks:
        checkFrame(seconds);
        break;
    case LaunchMode::BudgetProfile:
        profileFrame(seconds);
        break;
    case LaunchMode::Game:
    case LaunchMode::MarkerPreview:
        playFrame(now, seconds);
        break;
    case LaunchMode::SkyPreview:
        break; // Already drawn above.
    }
}

void Application::idle()
{
    // Sensor and gamepad events keep arriving, so waiting for an event would not idle.
    interruptPlay();
    SDL_Delay(idleMilliseconds);
}

bool Application::prepareRenderer()
{
    if (rendererHost_.lost())
        rendererHost_.suspend();
    if (rendererHost_.beginFrame(checks_ ? checks_->minimumImages() : 2))
        return true;
    interruptPlay();
    rendererHost_.waitBeforeRetry();
    return false;
}

void Application::drawSkyFrame(Uint64 now)
{
    view_.skyOnly = true;
    view_.heatHaze = false;
    view_.ambientSeconds = options_.smoke ? float(frames_) / skySmokeFrameRate : toSeconds(now);
    renderer_.drawFrame({session_.drawing(), session_.simulation().frame(), view_, {}, session_.attempt()});
    if (options_.smoke && ++frames_ >= skySmokeFrames)
        running_ = false;
}

// The shaders of the board are still being compiled, so only the interface can be drawn.
void Application::drawStartupFrame()
{
    interruptPlay();
    coverWindow();
    const auto [built, total] = renderer_.shaderProgress();
    const std::string label = "Preparing graphics " + std::to_string(built) + " / " + std::to_string(total);
    drawLoadingIndicator(ImGui::GetMainViewport()->GetCenter(), rendererHost_.interfaceScale(), label.c_str(),
                         float(built) / float(total));
    renderer_.drawInterface();
    if (checks_)
        changeRenderer(checks_->interruptStart());
}

void Application::drawLoadingFrame(Uint64 now)
{
    if (loadingFirstBoard_)
        coverWindow();
    drawLoadingIndicator(ImGui::GetMainViewport()->GetCenter(), rendererHost_.interfaceScale(),
                         "Generating maze...");
    view_.ambientSeconds = toSeconds(now);
    const auto& world = session_.simulation().frame();
    renderer_.drawFrame({session_.drawing(), world, view_, session_.look(glm::vec2(world.ball.position)),
                         session_.attempt()});
    if (checks_)
        checks_->countLoadingFrame();
}

bool Application::adoptLoadedBoard()
{
    const bool firstBoard = std::exchange(loadingFirstBoard_, false);
    try
    {
        session_.adopt(loader_.take());
        zoom_.refit();
        menu_.close();
        return true;
    }
    catch (const std::exception& error)
    {
        if (checks_)
            throw; // The remaining scenes would silently show the previous board.
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Board loading failed: %s", error.what());
        if (firstBoard)
        {
            session_.show(makePrototypeLevel());
            zoom_.refit();
        }
        menu_.reportLoadError(error.what());
        return firstBoard;
    }
}

void Application::playFrame(Uint64 now, float seconds)
{
    fitZoom();

    const MenuCommands commands = beginControls();
    applyInputCommands(commands);
    const bool hasFocus = focused();
    const InputFrame input = pollInput(commands, hasFocus, seconds);
    if (input.pressed(Action::Quit))
        running_ = false;
    // Without its device the ball would roll on by itself, so stop at the menu.
    const bool pauseForLostDevice = input_.takeDeviceLoss() && !menu_.open();
    const bool toggledMenu = pauseForLostDevice || commands.toggle || input.pressed(Action::Settings);
    if (toggledMenu)
    {
        menu_.toggle();
        interruptPlay();
    }
    applyBoardCommands(commands);

    const auto previousTick = session_.simulation().frame().tick;
    const bool playing = phase() == PlayPhase::Playing && !toggledMenu &&
                         std::holds_alternative<std::monostate>(commands.board);
    if (playing && hasFocus)
        advanceBall(input, !suppressLift_ && !commands.chooseSource, now, seconds);
    else
        holdPlay();

    const double played =
        double(session_.simulation().frame().tick - previousTick) * BoardSimulation::stepSeconds;
    showPlayFrame(input, now, played, playing && (hasFocus || options_.smoke));
}

void Application::showPlayFrame(const InputFrame& input, Uint64 now, double played, bool measurePlay)
{
    updateDisplay(input, now);
    const CameraMode camera = resolveCamera(menu_.settings().camera, input.builtInMotion, display_);
    // Automated smoke windows may never acquire input focus.
    const bool measuring = menu_.settings().showMeasurements && measurePlay;
    if (!measuring)
        frameTimings_.reset();

    WorldFrame visible = session_.interpolated();
    const glm::vec2 tilt = viewingTilt(input, visible);
    if (options_.mode == LaunchMode::MarkerPreview)
        poseMarkerPreview(visible, session_);
    endControls(input, visible, camera);

    const auto& settings = menu_.settings();
    view_ = {.mode = camera,
             .zoom = zoom_.value(),
             .viewingTilt = tilt,
             .ambientSeconds = toSeconds(now),
             .skyBrightness = settings.skyBrightness(),
             .ballAppearance = {.gold = settings.goldPercent / 100.f},
             .wireframe = settings.wireframe};
    // The simulation tick stops in menus, in the background and after a win.
    session_.fog().advance(played, settings.forgetRate);

    const bool presented =
        drawBoard(visible, session_.look(glm::vec2(visible.ball.position))) == FrameResult::Presented;
    if (!presented)
        interruptPlay();
    else if (measuring)
        frameTimings_.presented(SDL_GetTicksNS());
    if (presented && !options_.smoke)
        limiter_.wait();
    else
        limiter_.reset();
    if (++frames_ >= smokeFrames && options_.smoke)
        running_ = false;
}

// The script moves the ball and the camera. The menu is drawn, but neither it nor a controller acts.
void Application::checkFrame(float seconds)
{
    const InputFrame input = pollInput(beginControls(), focused(), seconds);
    if (!checks_->retrying())
        checks_->simulate(session_);
    WorldFrame visible = session_.interpolated();
    const auto& settings = menu_.settings();
    view_ = {.viewingTilt = visible.tiltRadians,
             .skyBrightness = settings.skyBrightness(),
             .ballAppearance = {.gold = settings.goldPercent / 100.f},
             .wireframe = settings.wireframe};
    checks_->pose(visible, view_, session_);
    if (!checks_->retrying())
        checks_->advanceFog(session_.fog());
    endControls(input, visible, view_.mode);

    auto sight = session_.look(glm::vec2(visible.ball.position));
    if (checks_->dropsSight())
        sight.polygon = {};
    if (const auto path = checks_->capturePath(); !path.empty())
        renderer_.captureNextFrame(path);
    const auto result = drawBoard(visible, sight);
    if (result != FrameResult::Presented)
    {
        if (result == FrameResult::RetryAfterRebuild && checks_->retryAfterRebuild())
            return;
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Renderer checks could not draw frame %s",
                     checks_->frameName().c_str());
        running_ = false;
        return;
    }
    changeRenderer(checks_->finishFrame(session_, loader_, window_));
    if (checks_->finished())
        running_ = false;
}

void Application::profileFrame(float seconds)
{
    const InputFrame input = pollInput(beginControls(), focused(), seconds);
    budget_.simulate(session_);
    WorldFrame visible = session_.interpolated();
    view_ = {.skyBrightness = menu_.settings().skyBrightness()};
    budget_.pose(visible, view_, session_);
    session_.fog().advance(1 / 60., menu_.settings().forgetRate);
    endControls(input, visible, view_.mode);

    renderer_.timeNextFrame(budget_.frame());
    if (drawBoard(visible, session_.look(glm::vec2(visible.ball.position))) != FrameResult::Presented)
        return; // The same frame is drawn again.
    budget_.presented(SDL_GetTicksNS());
    budget_.add(renderer_.takeGpuTimes());
    if (!budget_.finished())
        return;
    for (const auto& line : budget_.report())
        SDL_Log("%s", line.c_str());
    running_ = false;
}

void Application::changeRenderer(RendererChange change)
{
    switch (change)
    {
    case RendererChange::None:
        break;
    case RendererChange::Suspend:
        rendererHost_.suspend();
        break;
    case RendererChange::Shutdown:
        // A second shutdown must be harmless.
        rendererHost_.shutdown();
        rendererHost_.shutdown();
        break;
    }
}

MenuCommands Application::beginControls()
{
    placeControlsWindow(window_);
    // Show the backdrop while dragging its slider, then restore the normal menu tint.
    ImGui::SetNextWindowBgAlpha(menu_.open() ? (menu_.adjustingPicture() ? .12f : .93f) : 0.f);
    ImGuiWindowFlags flags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                             ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                             ImGuiWindowFlags_NoSavedSettings;
    if (!menu_.open())
        flags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
    ImGui::Begin("Board controls", nullptr, flags);
    if (!menu_.open())
        ImGui::SetScrollY(0);
    const auto& simulation = session_.simulation();
    const auto& level = session_.level();
    return menu_.controls({.scale = rendererHost_.interfaceScale(),
                           .requestedSource = input_.requestedSource(),
                           .maxAngleDegrees = input_.maxAngleDegrees(),
                           .finished = simulation.frame().finished,
                           .physics = level.physics,
                           .defaultPhysics = defaultPhysics_,
                           .appliedMaxSlope = simulation.mesh()->maxTerrainSlope(),
                           .seed = level.layout.floorPatternSeed,
                           .hasTouch = touchPresent_});
}

void Application::applyInputCommands(const MenuCommands& commands)
{
    if (commands.chooseSource)
    {
        haptics_.stop();
        const auto result = input_.selectSource(commands.chooseSource->selection);
        menu_.reportSelection(result == SourceSelectionResult::Selected);
        nextDisplayCheck_ = 0;
    }
    if (commands.maxAngleDegrees)
        input_.setMaxAngleDegrees(*commands.maxAngleDegrees);
    if (commands.calibrate)
        input_.trigger(Action::Calibrate);
    if (commands.hop)
        input_.trigger(Action::Hop);
}

InputFrame Application::pollInput(const MenuCommands& commands, bool hasFocus, float seconds)
{
    input_.addZoom(zoom_.takePinch());
    // The open menu is modal for the mouse, so drags cannot tilt the board behind it.
    ControlsUse controls = commands.controls;
    controls.hovered |= menu_.open();
    return input_.poll(seconds, uiInputContext(hasFocus, rightDrag_, controls));
}

void Application::applyBoardCommands(const MenuCommands& commands)
{
    std::visit(
        Overloaded{
            [](std::monostate) {},
            [&](NewLayout)
            { loader_.start(session_.simulation(), session_.level().physics, SDL_rand_bits()); },
            [&](const ApplyPhysics& apply) { loader_.start(session_.simulation(), apply.settings); },
            [&](Restart)
            {
                session_.restart();
                zoom_.refit();
                fitZoom();
                menu_.close();
            },
        },
        commands.board);
}

void Application::advanceBall(const InputFrame& input, bool acceptLift, Uint64 now, float seconds)
{
    zoom_.change(input.zoomDelta);
    const StepEvents events = session_.advance(input, input_.maxAngleDegrees(), seconds, acceptLift);
    const bool playing = running_ && options_.mode == LaunchMode::Game && !options_.smoke;
    if (playing && menu_.settings().vibration)
        haptics_.update(input, session_.simulation().frame(), session_.simulation().mesh()->materials(),
                        strongestImpact(events), SDL_NS_TO_MS(now));
    else
        haptics_.stop();
}

void Application::updateDisplay(const InputFrame& input, Uint64 now)
{
    // A dock can change the physical output while Gamescope retains its logical display.
    if ((input.builtInMotion || menu_.open()) && now >= nextDisplayCheck_)
    {
        display_ = windowDisplayLocation(window_);
        nextDisplayCheck_ = now + SDL_NS_PER_SECOND;
    }
}

void Application::endControls(const InputFrame& input, const WorldFrame& visible, CameraMode camera)
{
    const bool posed = posesWorld(options_.mode);
    const auto& world = posed ? visible : session_.simulation().frame();
    const auto& altars = session_.drawing().altars;
    const auto goal = altars.goal();
    menu_.status({.input = input,
                  .diagnostics = input_.diagnostics(),
                  .world = world,
                  .stats = frameTimings_.stats(),
                  .checkpointCount = altars.checkpoints().size(),
                  .ballInGoal = goal && objectStateIn(world, *goal).occupied,
                  .camera = camera,
                  .display = display_,
                  .hasTouch = touchPresent_,
                  .posed = posed});
    menu_.scrollByTouch();
    ImGui::End();
}

FrameResult Application::drawBoard(const WorldFrame& visible, const VisibilityFrame& sight)
{
    return renderer_.drawFrame({session_.drawing(), visible, view_, sight, session_.attempt()});
}

bool Application::focused() const
{
    return (SDL_GetWindowFlags(window_) & SDL_WINDOW_INPUT_FOCUS) != 0;
}

void Application::fitZoom()
{
    const ImVec2 size = ImGui::GetMainViewport()->Size;
    zoom_.fit(size.x, size.y);
}
} // namespace vt

#include "app/ball_haptics.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "input/input_system.h"
#include "input/pinch_zoom.h"
#include "play/simulation.h"
#include "render/renderer.h"
#include "ui/display_location.h"
#include "ui/frame_timings.h"
#include "ui/game_menu.h"
#include "ui/ui_input.h"
#include "view/visibility.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <bit>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <exception>
#include <future>
#include <limits>
#include <stdexcept>
#include <string>
#include <utility>
using namespace vt;

namespace
{
struct LoadedBoard
{
    BoardSimulation simulation;
    std::optional<BoardDrawing> drawing;
};

// A rare generated outline can defeat the floor mesher. Another seed is as good as the first one.
void resetRandomLevel(BoardSimulation& simulation, const BoardPhysicsSettings& settings, std::uint32_t seed)
{
    constexpr int attempts = 4;
    // Differs from the step of generateMaze, which would replay the same layout.
    for (int attempt = 1;; ++attempt, seed += 0x6a09e667u)
    {
        try
        {
            simulation.reset(makeRandomLevel(seed, settings));
            return;
        }
        catch (const std::logic_error& error)
        {
            SDL_Log("Layout seed %u failed (attempt %d of %d): %s", static_cast<unsigned>(seed), attempt,
                    attempts, error.what());
            if (attempt == attempts)
                throw;
        }
    }
}

// Workers own their simulation copy. Vulkan, ImGui and the active run stay on the main thread.
auto loadBoard(BoardSimulation current, BoardPhysicsSettings settings, std::optional<std::uint32_t> seed)
{
    return std::async(std::launch::async,
                      [current = std::move(current), settings, seed]() mutable
                      {
                          const auto previousMesh = current.mesh();
                          if (seed)
                              resetRandomLevel(current, settings, *seed);
                          else
                              current.restartWithPhysics(settings);
                          LoadedBoard result{std::move(current), std::nullopt};
                          if (result.simulation.mesh() != previousMesh)
                              result.drawing.emplace(result.simulation.mesh());
                          return result;
                      });
}

constexpr unsigned firstLightingFrame = 1031;
constexpr unsigned roomViews = 4;
constexpr float lifts[] = {0, .5f, 2.f, 5.f};
constexpr unsigned firstHopFrame = firstLightingFrame + roomViews + 2 * std::size(lifts);
constexpr unsigned firstMaterialFrame = firstHopFrame + 60;
constexpr BallAppearance materialChecks[] = {
    {{.5f, .5f, .5f}, .5f, 0, false},     {{.95f, .16f, .07f}, .5f, 0, false},
    {{.07f, .22f, .95f}, .5f, 0, false},  {{.06f, .06f, .06f}, .5f, 0, false},
    {{.88f, .88f, .88f}, .32f, 0, false}, {{.88f, .88f, .88f}, .9f, 0, false},
    {{.98f, .78f, .37f}, .4f, 1, false},  {}};
constexpr unsigned firstBounceFrame = firstMaterialFrame + std::size(materialChecks);
// White, red, blue, near-black and two orientations of the same football.
constexpr unsigned bounceMaterials[] = {5, 1, 2, 3, 7, 7};
constexpr unsigned firstPartitionFrame = firstBounceFrame + 3 * std::size(bounceMaterials);
constexpr unsigned firstLavaLightFrame = firstPartitionFrame + 2;
constexpr unsigned rendererCheckFrames = firstLavaLightFrame + 10;

// Sample the long camera and fog scenes. Later scenes change with every frame, apart from the hop.
bool capturedCheckFrame(unsigned frame)
{
    constexpr unsigned sampling = 10;
    const bool hop = frame >= firstHopFrame && frame < firstMaterialFrame;
    return frame % sampling == 0 || (frame >= firstLightingFrame && !hop);
}

std::string checkFramePath(const std::string& directory, unsigned frame)
{
    char name[32];
    std::snprintf(name, sizeof(name), "/frame-%04u.bmp", frame);
    return directory + name;
}

// Only the marker preview and the scripted renderer checks use synthetic capture values.
void previewCheckpointCapture(WorldFrame& visible, bool rendererChecks, unsigned frames)
{
    visible.visitedCheckpoints = {true, false};
    visible.activeCheckpoint = 0;
    visible.chargingCheckpoint = 1;
    if (!rendererChecks || frames >= 80)
        visible.checkpointHold = .56f;
    else if (frames < 40)
        visible.checkpointHold = float(frames) / 40.f;
    else
    {
        visible.activeCheckpoint = frames < 76 ? 1 : 0;
        visible.visitedCheckpoints[1] = true;
        visible.chargingCheckpoint.reset();
        visible.checkpointHold = 0;
        if (frames >= 50 && frames < 76)
        {
            visible.chargingCheckpoint = 0;
            visible.checkpointHold = float(frames - 50) / 26.f;
        }
    }
}

void previewLava(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    // Keep the camera, heat wave and ball pose fixed within each exposure pair.
    const float r = level.ball.radius;
    visible.falling = true;
    visible.fallOrigin = {0, 0, lavaHeight + r};
    visible.lavaFlash = index % 2 ? 1.f : 0.f;
    const glm::vec3 positions[] = {
        {2.5f, 0, r}, {1.f, 0, r}, {0, 0, lavaHeight + r}, {0, 0, lavaHeight - 2 * r}, {0, 0, 2.5f * r}};
    visible.ball.position = positions[index / 2];
    visible.ball.orientation = {1, 0, 0, 0};
    visible.tiltRadians = {};
    view.mode = CameraMode::BehindGlass;
    view.viewingTilt = {0, index < 8 ? .15f : .55f};
    view.zoom = 1.9f;
    view.heatHaze = false;
}

void previewBounce(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    const auto pose = index / std::size(bounceMaterials);
    const auto finish = index % std::size(bounceMaterials);
    const float r = level.ball.radius;
    visible.riseAboveSupport = pose == 2 ? 1.5f * r : 0.f;
    visible.ball.position = {0, level.halfSize.y - 1.35f * r, r + visible.riseAboveSupport};
    visible.ball.orientation = finish == 5 ? glm::quat(.5f, .5f, .5f, .5f) : glm::quat(1, 0, 0, 0);
    view.mode = CameraMode::BehindGlass;
    view.viewingTilt = {0, pose == 1 ? .16f : .61f};
    view.zoom = 1.9f;
    view.ballAppearance = materialChecks[bounceMaterials[finish]];
}

void previewLighting(unsigned index, const LevelDefinition& level, WorldFrame& visible, BoardView& view)
{
    const float radius = level.ball.radius;
    visible.ball.orientation = {1, 0, 0, 0};
    if (index < roomViews)
    {
        // Same ball in the north wall's shadow in both views.
        visible.ball.position = {0, level.halfSize.y - radius - .08f, radius};
        visible.riseAboveSupport = 0;
        visible.tiltRadians = index < 2 ? glm::vec2(0) : glm::vec2(.24f, -.16f);
        view.mode = index % 2 == 0 ? CameraMode::TiltBoard : CameraMode::BehindGlass;
    }
    else
    {
        // Hold the glass still while the ball rises past the wall in two opposite corners.
        const auto step = index - roomViews;
        const glm::vec2 corner = step < std::size(lifts) ? glm::vec2(-1, 1) : glm::vec2(1, -1);
        visible.riseAboveSupport = lifts[step % std::size(lifts)] * radius;
        visible.ball.position = {corner * (level.halfSize - 1.3f * radius),
                                 radius + visible.riseAboveSupport};
        visible.tiltRadians = corner * .20f;
        view.mode = CameraMode::BehindGlass;
    }
    view.viewingTilt = visible.tiltRadians;
    view.zoom = 1.9f;
}

void drawLoading(ImVec2 center, float scale)
{
    auto* draw = ImGui::GetForegroundDrawList();
    const char* label = "Generating maze...";
    const auto size = ImGui::CalcTextSize(label);
    const float radius = 11 * scale;
    draw->AddRectFilled({center.x - size.x * .5f - 18 * scale, center.y - 31 * scale},
                        {center.x + size.x * .5f + 18 * scale, center.y + size.y + 15 * scale},
                        IM_COL32(16, 24, 37, 245), 8 * scale);
    const float angle = float(std::fmod(ImGui::GetTime() * 4.5, 6.283185));
    draw->PathArcTo({center.x, center.y - 11 * scale}, radius, angle, angle + 4.7f, 24);
    draw->PathStroke(IM_COL32(182, 218, 244, 255), 0, 2.5f * scale);
    draw->AddText({center.x - size.x * .5f, center.y + 5 * scale}, IM_COL32_WHITE, label);
}

bool hasDirectTouch()
{
    int count = 0;
    const auto devices = SDL_GetTouchDevices(&count);
    bool direct = false;
    for (int i = 0; i < count; ++i)
        direct |= SDL_GetTouchDeviceType(devices[i]) == SDL_TOUCH_DEVICE_DIRECT;
    SDL_free(devices);
    return direct;
}

void routeBoardTouch(PinchZoom& pinch, const SDL_TouchFingerEvent& e, SDL_Window* window,
                     const GameMenu& menu)
{
    if (e.windowID != SDL_GetWindowID(window) || SDL_GetTouchDeviceType(e.touchID) != SDL_TOUCH_DEVICE_DIRECT)
        return;
    if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED)
    {
        pinch.up(e.touchID, e.fingerID, e.type == SDL_EVENT_FINGER_CANCELED);
        return;
    }
    int width, height;
    if (!SDL_GetWindowSizeInPixels(window, &width, &height) || width <= 0 || height <= 0)
        return;
    const glm::vec2 pixels{e.x * width, e.y * height};
    if (e.type == SDL_EVENT_FINGER_DOWN)
    {
        // ImGui hit boxes use window coordinates even on high-DPI displays.
        const bool field =
            SDL_GetWindowSize(window, &width, &height) && menu.touchOnField({e.x * width, e.y * height});
        pinch.down(e.touchID, e.fingerID, pixels, field);
    }
    else if (e.type == SDL_EVENT_FINGER_MOTION)
        pinch.move(e.touchID, e.fingerID, pixels);
}
} // namespace

int main(int argc, char** argv)
{
    bool smoke = false, rendererChecks = false, previewMarkers = false, showVisibility = false;
    bool showMeasurements = false, heatHaze = true, previewSky = false, wireframe = false;
    std::string captureDirectory;
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--smoke") == 0)
            smoke = true;
        if (std::strcmp(argv[i], "--renderer-checks") == 0)
            smoke = rendererChecks = true;
        if (std::strcmp(argv[i], "--show-visibility") == 0)
            showVisibility = true;
        if (std::strcmp(argv[i], "--show-measurements") == 0)
            showMeasurements = true;
        if (std::strcmp(argv[i], "--wireframe") == 0)
            wireframe = true;
        if (std::strcmp(argv[i], "--no-heat-haze") == 0)
            heatHaze = false;
        if (std::strcmp(argv[i], "--preview-sky") == 0)
            previewSky = true;
        if (std::strcmp(argv[i], "--preview-markers") == 0)
            previewMarkers = true;
        if (std::strcmp(argv[i], "--capture-frames") == 0 && i + 1 < argc)
            captureDirectory = argv[++i];
    }
    previewMarkers |= rendererChecks;
    previewSky = previewSky && !rendererChecks;
    SDL_SetHint(SDL_HINT_ANDROID_BLOCK_ON_PAUSE, "0");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_PS5, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_HIDAPI_STEAMDECK, "1");
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    SDL_SetHint(SDL_HINT_ORIENTATIONS, "Portrait");
    SDL_SetHint(SDL_HINT_MOUSE_TOUCH_EVENTS, "0");
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD | SDL_INIT_SENSOR))
    {
        SDL_Log("SDL init: %s", SDL_GetError());
        return 1;
    }
    SDL_Window* window =
        SDL_CreateWindow(previewSky ? "VulkanTest - Sky" : "VulkanTest - First Board", 1100, 820,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window)
    {
        SDL_Log("Window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
    int result = 0;
    try
    {
        if (rendererChecks)
            shutdownRenderer();
        const bool captureFrames = rendererChecks && !captureDirectory.empty();
        if (captureFrames)
        {
            if (!SDL_CreateDirectory(captureDirectory.c_str()))
                throw std::runtime_error(SDL_GetError());
            enableFrameCapture();
        }
        float scale = 0;
        ImGuiStyle baseStyle;
        auto scaleUi = [&]()
        {
            const float currentScale = std::clamp(SDL_GetWindowDisplayScale(window), 1.0f, 3.0f);
            if (currentScale == scale)
                return;
            scale = currentScale;
            ImGui::GetStyle() = baseStyle;
            ImGui::GetStyle().ScaleAllSizes(scale);
            ImGui::GetIO().FontGlobalScale = scale;
            ImGui::GetIO().IniFilename = nullptr;
        };
        bool rendererActive = false;
        {
            InputSystem input;
            BallHaptics haptics;
            RightDragOwner rightDrag = RightDragOwner::None;
            GameMenu menu(showVisibility, showMeasurements, heatHaze, wireframe);
            FrameTimings frameTimings;
            BoardSimulation simulation(previewMarkers ? makePrototypeLevel() : LevelDefinition{});
            VisibilitySystem visibility(*simulation.mesh());
            FogClock fog;
            BoardDrawing drawing(simulation.mesh());
            const auto defaultPhysics = simulation.level().physicsSettings();
            std::future<LoadedBoard> pendingBoard;
            if (!previewMarkers && !previewSky)
                pendingBoard = loadBoard(simulation, defaultPhysics, SDL_rand_bits());
            BoardView lastView;
            lastView.heatHaze = heatHaze;
            bool loadingFirstBoard = pendingBoard.valid();
            unsigned loadCheckFrames = 0;
            Uint64 loadCheckStart = 0;
            WorldFrame previous = simulation.frame();
            double accumulator = 0;
            float pendingLift = 0;
            bool running = true, background = false;
            float zoom = 1;
            bool initialZoomPending = true;
            PinchZoom pinch;
            bool touchPresent = hasDirectTouch();
            DisplayLocation display = DisplayLocation::Unknown;
            Uint64 nextDisplayCheck = 0;
            unsigned frames = 0;
            unsigned surfaceFailures = 0;
            // Log attempts 1, 2, 4, 8... and slow down while the window has no usable surface.
            const auto waitForSurface = [&surfaceFailures](const char* reason)
            {
                if (std::has_single_bit(++surfaceFailures))
                    SDL_LogWarn(SDL_LOG_CATEGORY_APPLICATION, "Vulkan surface unavailable (attempt %u): %s",
                                surfaceFailures, reason);
                SDL_Delay(std::min(16u * surfaceFailures, 250u));
            };
            Uint64 last = SDL_GetTicksNS();
#ifdef __ANDROID__
            constexpr Uint64 frameIntervalNs = SDL_NS_PER_SECOND / 30;
            Uint64 nextFrameNs = 0;
#endif
            while (running)
            {
                bool suppressLift = background || pendingBoard.valid() || !rendererActive;
                SDL_Event e;
                while (SDL_PollEvent(&e))
                {
                    // SDL also synthesizes a mouse button for the first touch. A field gesture must
                    // never arm an ImGui button, even if multiple finger samples arrive in one frame.
                    const bool mouseDown = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN;
                    const bool fieldPress = mouseDown && menu.touchOnField({e.button.x, e.button.y});
                    if (rendererActive && !(fieldPress && e.button.which == SDL_TOUCH_MOUSEID))
                        ImGui_ImplSDL3_ProcessEvent(&e);
                    // A click starting on the HUD stays there even if the pointer moves before poll().
                    if (!mouseDown || fieldPress)
                        input.onEvent(e);
                    if (e.type >= SDL_EVENT_FINGER_DOWN && e.type <= SDL_EVENT_FINGER_CANCELED &&
                        rendererActive && !background &&
                        (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
                    {
                        if (e.type == SDL_EVENT_FINGER_DOWN &&
                            SDL_GetTouchDeviceType(e.tfinger.touchID) == SDL_TOUCH_DEVICE_DIRECT)
                            touchPresent = true;
                        routeBoardTouch(pinch, e.tfinger, window, menu);
                    }
                    const bool displayChanged =
                        (e.type >= SDL_EVENT_DISPLAY_FIRST && e.type <= SDL_EVENT_DISPLAY_LAST) ||
                        e.type == SDL_EVENT_WINDOW_DISPLAY_CHANGED ||
                        e.type == SDL_EVENT_DID_ENTER_FOREGROUND;
                    if (displayChanged)
                        nextDisplayCheck = 0;
                    if (displayChanged || e.type == SDL_EVENT_WINDOW_RESIZED ||
                        e.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED ||
                        e.type == SDL_EVENT_WINDOW_SAFE_AREA_CHANGED || e.type == SDL_EVENT_WINDOW_FOCUS_LOST)
                        pinch.reset();
                    if (e.type == SDL_EVENT_GAMEPAD_ADDED || e.type == SDL_EVENT_GAMEPAD_REMOVED ||
                        e.type == SDL_EVENT_GAMEPAD_REMAPPED)
                        menu.devicesChanged();
                    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WINDOW_MINIMIZED ||
                        e.type == SDL_EVENT_GAMEPAD_REMOVED)
                        haptics.stop();
                    if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WINDOW_MINIMIZED ||
                        e.type == SDL_EVENT_GAMEPAD_REMOVED || e.type == SDL_EVENT_MOUSE_REMOVED ||
                        e.type == SDL_EVENT_KEYBOARD_REMOVED)
                        suppressLift = true;
                    if (previewSky && e.type == SDL_EVENT_KEY_DOWN &&
                        (e.key.key == SDLK_ESCAPE || e.key.key == SDLK_AC_BACK))
                        running = false;
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                        running = false;
                    if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_DID_ENTER_BACKGROUND)
                    {
                        haptics.stop();
                        background = true;
                        suppressLift = true;
                        pinch.reset();
                        accumulator = 0;
                        pendingLift = 0;
                        rightDrag = RightDragOwner::None;
#ifdef __ANDROID__
                        if (rendererActive)
                        {
                            suspendRenderer();
                            rendererActive = false;
                            SDL_Log("Vulkan suspended");
                        }
#endif
                    }
                    if (e.type == SDL_EVENT_DID_ENTER_FOREGROUND)
                    {
                        background = false;
                        last = SDL_GetTicksNS();
                    }
                    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_AC_BACK && !e.key.repeat &&
                        !pendingBoard.valid())
                    {
                        menu.toggle();
                        pinch.reset();
                    }
                }
                if (!running)
                    break;
                Uint64 now = SDL_GetTicksNS();
                float dt = std::clamp(float(now - last) * 1e-9f, 0.0001f, 0.05f);
                last = now;
                if (background || !rendererActive || rendererSurfaceLost() || pendingBoard.valid())
                    frameTimings.reset();
                if (background || (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
                {
                    // Sensor and gamepad events keep arriving, so waiting for an event would not idle.
                    input.discardPending();
                    haptics.stop();
                    frameTimings.reset();
                    SDL_Delay(100);
                    continue;
                }
                if (rendererActive && rendererSurfaceLost())
                {
                    pinch.reset();
                    haptics.stop();
                    suspendRenderer();
                    rendererActive = false;
                }
                if (!rendererActive)
                {
#ifdef __ANDROID__
                    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
                    {
                        SDL_Delay(16);
                        continue;
                    }
#endif
                    if (!initRenderer(window))
                    {
                        waitForSurface(SDL_GetError());
                        continue;
                    }
                    baseStyle = ImGui::GetStyle();
                    scale = 0;
                    scaleUi();
                    rendererActive = true;
                    SDL_Log("Vulkan resumed");
                }
                scaleUi();
                const uint32_t minimumImages = rendererChecks && frames >= 80 && frames < 160 ? 4 : 2;
                if (!beginRendererFrame(window, minimumImages))
                {
                    frameTimings.reset();
                    haptics.stop();
                    if (rendererSurfaceLost())
                        waitForSurface("lost while preparing a frame");
                    else
                        SDL_Delay(16);
                    continue;
                }
                surfaceFailures = 0;
                if (previewSky)
                {
                    lastView.skyOnly = true;
                    lastView.heatHaze = false;
                    lastView.ambientSeconds =
                        smoke ? float(frames) / 60.f : float(double(now) / SDL_NS_PER_SECOND);
                    renderFrame(simulation.level(), drawing, simulation.frame(), lastView, {});
                    if (smoke && ++frames >= 480)
                        running = false;
                    continue;
                }
                const ImGuiViewport* viewport = ImGui::GetMainViewport();
                const bool validViewport = viewport->Size.x > 0 && viewport->Size.y > 0;
                if (pendingBoard.valid())
                {
                    // Presses made on the loading screen must not act on the new board.
                    input.discardPending();
                    pinch.reset();
                    if (pendingBoard.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                    {
                        haptics.stop();
                        accumulator = 0;
                        pendingLift = 0;
                        if (loadingFirstBoard)
                            ImGui::GetForegroundDrawList()->AddRectFilled(
                                viewport->Pos,
                                {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y},
                                IM_COL32(10, 16, 26, 255));
                        drawLoading(viewport->GetCenter(), scale);
                        lastView.ambientSeconds = float(double(now) / SDL_NS_PER_SECOND);
                        renderFrame(simulation.level(), drawing, simulation.frame(), lastView,
                                    visibility.update(glm::vec2(simulation.frame().ball.position), fog));
                        if (loadCheckStart)
                            ++loadCheckFrames;
                        continue;
                    }
                    // If even the first load fails, play continues on the default board.
                    loadingFirstBoard = false;
                    try
                    {
                        auto next = pendingBoard.get();
                        // Build everything that can fail before replacing the active board.
                        if (next.drawing)
                        {
                            visibility = VisibilitySystem(*next.simulation.mesh());
                            drawing = std::move(*next.drawing);
                        }
                        simulation = std::move(next.simulation);
                        fog.restart();
                        previous = simulation.frame();
                        accumulator = 0;
                        pendingLift = 0;
                        initialZoomPending = true;
                        dt = 0;
                        menu.close();
                    }
                    catch (const std::exception& error)
                    {
                        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "Board loading failed: %s", error.what());
                        menu.reportPhysicsError(error.what());
                    }
                }
                if (initialZoomPending && validViewport)
                {
                    zoom = defaultBoardZoom(viewport->Size.x, viewport->Size.y);
                    initialZoomPending = false;
                }
                SDL_Rect safe{};
                if (SDL_GetWindowSafeArea(window, &safe) && safe.w > 0 && safe.h > 0)
                {
                    ImGui::SetNextWindowPos(ImVec2(float(safe.x), float(safe.y)));
                    ImGui::SetNextWindowSize(ImVec2(float(safe.w), float(safe.h)));
                }
                else
                {
                    ImGui::SetNextWindowPos(viewport->WorkPos);
                    ImGui::SetNextWindowSize(viewport->WorkSize);
                }
                // Show the backdrop while dragging its slider, then restore the normal menu tint.
                ImGui::SetNextWindowBgAlpha(menu.open() ? (menu.adjustingSky() ? .12f : .93f) : 0.f);
                ImGuiWindowFlags controlsFlags = ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize |
                                                 ImGuiWindowFlags_NoCollapse | ImGuiWindowFlags_NoMove |
                                                 ImGuiWindowFlags_NoSavedSettings;
                if (!menu.open())
                    controlsFlags |= ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse;
                ImGui::Begin("Board controls", nullptr, controlsFlags);
                if (!menu.open())
                    ImGui::SetScrollY(0);
                const auto commands = menu.controls(
                    scale, input.requestedSource(), input.maxAngleDegrees, simulation.frame().goal,
                    simulation.level().physicsSettings(), defaultPhysics,
                    simulation.mesh()->maxTerrainSlope(), simulation.level().floorPatternSeed, touchPresent);
                if (commands.chooseSource)
                {
                    haptics.stop();
                    menu.reportSelection(input.selectSource(*commands.chooseSource));
                    nextDisplayCheck = 0;
                }
                if (commands.maxAngleDegrees)
                    input.maxAngleDegrees = *commands.maxAngleDegrees;
                if (commands.calibrate)
                    input.trigger(Action::Calibrate);
                if (commands.hop)
                    input.trigger(Action::Hop);
                const bool focused = (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0;
                // The open menu is modal for the mouse, so drags cannot tilt the board behind it.
                input.addZoom(zoom * (pinch.takeFactor() - 1));
                const InputFrame frame = input.poll(
                    dt, uiInputContext(focused, rightDrag, commands.controlsHovered || menu.open()));
                if (frame.pressed(Action::Quit))
                    running = false;
                const bool toggledMenu = commands.toggle || frame.pressed(Action::Settings);
                if (toggledMenu)
                {
                    menu.toggle();
                    pinch.reset();
                }
                const bool reset = commands.restart;
                if (commands.newLayout)
                    pendingBoard =
                        loadBoard(simulation, simulation.level().physicsSettings(), SDL_rand_bits());
                else if (commands.restartWithPhysics)
                    pendingBoard = loadBoard(simulation, *commands.restartWithPhysics, std::nullopt);
                else if (reset)
                    simulation.reset(simulation.level());
                if (reset)
                {
                    fog.restart();
                    initialZoomPending = !validViewport;
                    if (validViewport)
                        zoom = defaultBoardZoom(viewport->Size.x, viewport->Size.y);
                    pinch.reset();
                    menu.close();
                }
                const auto previousTick = simulation.frame().tick;
                const bool shadeCheck = rendererChecks && frames >= firstLightingFrame;
                const bool fallCheck = rendererChecks && frames >= 861 && !shadeCheck;
                const bool hopCheck =
                    rendererChecks && frames >= firstHopFrame && frames < firstMaterialFrame;
                if (hopCheck)
                {
                    // Launch once after six resting frames. Let the usual contact solver land the ball.
                    simulation.step({}, 0.f, {}, frames == firstHopFrame + 6 ? 4.f : 0.f);
                    simulation.step({}, 0.f);
                    previous = simulation.frame();
                    accumulator = 0;
                }
                else if (fallCheck)
                {
                    // Two 120 Hz ticks per captured frame, independent of controller input and focus.
                    simulation.step({1, 0}, 14.f);
                    simulation.step({1, 0}, 14.f);
                    if (previous.falling != simulation.frame().falling)
                        SDL_Log("Lava check frame=%u flash=%.2f respawns=%u", frames,
                                simulation.frame().lavaFlash, simulation.frame().respawns);
                    previous = simulation.frame();
                    accumulator = 0;
                }
                // The checks script every pose. A connected controller must not move the ball.
                else if (!rendererChecks && !pendingBoard.valid() && !menu.open() && focused &&
                         !toggledMenu && !reset)
                {
                    zoom = std::clamp(zoom + frame.zoomDelta, 0.65f, 1.9f);
                    float impactImpulse = 0;
                    if (suppressLift || !frame.available || frame.pressed(Action::Calibrate) ||
                        commands.chooseSource)
                        pendingLift = 0;
                    else if (frame.pressed(Action::Hop))
                        pendingLift = simulation.hopSpeed();
                    else
                        pendingLift = std::max(pendingLift, frame.liftSpeed);
                    accumulator += dt;
                    while (accumulator >= BoardSimulation::stepSeconds)
                    {
                        previous = simulation.frame();
                        const float liftSpeed = std::exchange(pendingLift, 0.f);
                        const float stepImpulse = simulation.step(
                            frame.available ? glm::vec2(frame.tiltX, frame.tiltY) : glm::vec2(0),
                            input.maxAngleDegrees, frame.boardAcceleration, liftSpeed);
                        impactImpulse = std::max(impactImpulse, stepImpulse);
                        accumulator -= BoardSimulation::stepSeconds;
                    }
                    if (menu.vibrationEnabled() && running && !smoke && !previewMarkers)
                        haptics.update(frame, simulation.frame(), simulation.level(), impactImpulse,
                                       SDL_NS_TO_MS(now));
                    else
                        haptics.stop();
                }
                else
                {
                    haptics.stop();
                    accumulator = 0;
                    pendingLift = 0;
                    previous = simulation.frame();
                }

                // A dock can change the physical output while Gamescope retains its logical display.
                if ((frame.builtInMotion || menu.open()) && now >= nextDisplayCheck)
                {
                    display = windowDisplayLocation(window);
                    nextDisplayCheck = now + SDL_NS_PER_SECOND;
                }
                const CameraMode camera = resolveCamera(menu.cameraChoice(), frame.builtInMotion, display);
                // Automated smoke windows may never acquire input focus.
                const bool measuring = menu.showMeasurements() && !menu.open() && (focused || smoke) &&
                                       !pendingBoard.valid() && !reset && !toggledMenu;
                if (!measuring)
                    frameTimings.reset();
                WorldFrame visible = simulation.frame();
                const float alpha = static_cast<float>(accumulator / BoardSimulation::stepSeconds);
                if (previous.respawns == visible.respawns)
                {
                    visible.ball.position = glm::mix(previous.ball.position, visible.ball.position, alpha);
                    visible.riseAboveSupport =
                        glm::mix(previous.riseAboveSupport, visible.riseAboveSupport, alpha);
                    visible.ball.orientation =
                        glm::slerp(previous.ball.orientation, visible.ball.orientation, alpha);
                }
                visible.tiltRadians = glm::mix(previous.tiltRadians, visible.tiltRadians, alpha);
                const bool sensorInput =
                    frame.source == InputSource::DeviceMotion || frame.source == InputSource::GamepadMotion;
                // A manually selected glass view can be previewed with a stick, mouse or keyboard.
                const glm::vec2 viewingTilt =
                    sensorInput ? glm::vec2(frame.physicalTilt.right, frame.physicalTilt.forward)
                                : visible.tiltRadians;
                const auto& level = simulation.level();
                if (previewMarkers && !fallCheck)
                    visible.grassTrail = {}; // Scripted poses do not follow the simulated contact path.
                if (previewMarkers && !fallCheck && !shadeCheck)
                {
                    previewCheckpointCapture(visible, rendererChecks, frames);
                    glm::vec2 point{0};
                    if (rendererChecks && frames >= 80)
                    {
                        // Seed 913. Check a beacon, a partly hidden shaft, a view
                        // along a rounded wall and a separate wall behind a corner.
                        if (frames < 160)
                            point = {-13, 6};
                        else if (frames < 224)
                            point = {-9, 1 + .55f * std::sin((frames - 160) * .08f)};
                        else if (frames < 232)
                            point = {-6.46f, -13.67f + .045f * (float(frames) - 228)};
                        else if (frames < 240)
                            point = {13, -15}; // A hidden wall runs close to a grazing sight ray.
                        else if (frames < 248)
                            point = {11.15f, -14.32f}; // Rounded tip and three-way joint.
                        else if (frames < 256)
                            point = {14.1f, -14.35f}; // Opposite tip and its joint with the frame.
                        else if (frames < 321)
                            point = {12.36f, -13.3f + .01f * (float(frames) - 288)};
                        else if (frames <= 417)
                            point = {-2.65f, -.65f - .01f * (frames - 321)};
                        else
                            point = frames == 418 || frames == 483 || frames == 486
                                        ? glm::vec2(-.25f, 2.65f)   // See the pit beyond the wall.
                                        : glm::vec2(-2.65f, -.65f); // Only the memory remains.
                        visible.tiltRadians = {0, 0};
                        visible.riseAboveSupport = 0;
                    }
                    visible.ball.position = {point,
                                             simulation.mesh()->floorHeight(point) + level.ball.radius};
                    visible.goal = GoalState::InGoal;
                    visible.goalHold = .64f;
                    visible.falling = false;
                }
                menu.status(frame, input.diagnostics(), previewMarkers ? visible : simulation.frame(), level,
                            camera, display, touchPresent, frameTimings.stats(), previewMarkers);
                menu.scrollByTouch();
                ImGui::End();
                const CameraMode renderedCamera =
                    rendererChecks && frames < 160 ? CameraMode::BehindGlass : camera;
                lastView = {renderedCamera,  zoom,
                            viewingTilt,     float(double(now) / SDL_NS_PER_SECOND),
                            menu.heatHaze(), menu.skyBrightness()};
                lastView.wireframe = menu.wireframe();
                if (rendererChecks && frames < 80)
                {
                    // Repeat the same camera sweep before and after changing the active checkpoint.
                    lastView.zoom = .8f;
                    lastView.viewingTilt = {.35f * std::sin((frames % 40) * .16f), -.30f};
                }
                if (rendererChecks && frames >= 80)
                {
                    lastView.zoom = frames >= 224 && frames < 232 ? 1.35f : .85f;
                    if (frames >= 240)
                        lastView.zoom = frames < 256 ? 1.9f : 1.25f;
                    if (frames >= 321)
                        lastView.zoom = .95f;
                    if (frames < 160)
                        lastView.viewingTilt = {.28f * std::sin((frames - 80) * .08f), .12f};
                }
                if (rendererChecks && frames >= 493 && frames < 621)
                {
                    // The north wall is outside the close view but its shadow falls inside it.
                    const unsigned step = (frames - 493) % 64;
                    const float travel = float(step) / 63.f;
                    const glm::vec2 tilt =
                        step < 32 ? glm::vec2(0) : glm::vec2(.32f, -.24f) * ((step - 32) / 31.f);
                    visible.ball.position = {travel - .5f, 17.f, level.ball.radius};
                    visible.ball.orientation = {1, 0, 0, 0};
                    visible.tiltRadians = tilt;
                    lastView.mode = frames < 557 ? CameraMode::TiltBoard : CameraMode::BehindGlass;
                    lastView.viewingTilt = tilt;
                    lastView.zoom = step < 16 ? 1.f : 1.9f;
                }
                if (hopCheck)
                {
                    // Show the simulated vertical motion over unmarked flat floor, away from the start ring.
                    visible.ball.position.x = 0;
                    lastView.mode = CameraMode::BehindGlass;
                    lastView.viewingTilt = {-.63f, 0};
                    lastView.zoom = 1.9f;
                }
                else if (rendererChecks && frames >= firstLavaLightFrame)
                    previewLava(frames - firstLavaLightFrame, level, visible, lastView);
                else if (rendererChecks && frames >= firstPartitionFrame)
                {
                    // Only the ball color changes. The floor beyond the partition must stay identical.
                    visible.ball.position = {0, -.75f, level.ball.radius};
                    visible.ball.orientation = {1, 0, 0, 0};
                    visible.tiltRadians = {};
                    lastView.mode = CameraMode::TiltBoard;
                    lastView.zoom = 1.9f;
                    lastView.ballAppearance = materialChecks[frames == firstPartitionFrame ? 1 : 2];
                }
                else if (rendererChecks && frames >= firstBounceFrame)
                    previewBounce(frames - firstBounceFrame, level, visible, lastView);
                else if (rendererChecks && frames >= firstMaterialFrame)
                {
                    // Isolate the optical finish with a fixed pose next to the north-wall shadow.
                    visible.ball.position = {0, level.halfSize.y - 1.7f, level.ball.radius};
                    visible.ball.orientation = {1, 0, 0, 0};
                    visible.riseAboveSupport = 0;
                    lastView.mode = CameraMode::TiltBoard;
                    lastView.zoom = 1.9f;
                    lastView.ballAppearance = materialChecks[frames - firstMaterialFrame];
                }
                else if (shadeCheck)
                    previewLighting(frames - firstLightingFrame, level, visible, lastView);
                else if (fallCheck)
                {
                    lastView.mode = CameraMode::TiltBoard;
                    lastView.zoom = 1.9f;
                }
                else if (rendererChecks && frames >= 621)
                {
                    // Hold both cameras still so refraction is distinguishable from camera motion.
                    const bool glass = frames >= 741;
                    visible.ball.position = {-6.65f, 0, level.ball.radius};
                    lastView.mode = glass ? CameraMode::BehindGlass : CameraMode::TiltBoard;
                    lastView.viewingTilt = glass ? glm::vec2(-.27f, .23f) : glm::vec2(0);
                    visible.tiltRadians = lastView.viewingTilt;
                    lastView.zoom = 1.9f;
                }
                // The simulation tick stops in menus, in the background and after a win.
                const double played = double(visible.tick - previousTick) * BoardSimulation::stepSeconds;
                if (rendererChecks)
                {
                    // Make lava and stars reproducible across GPU captures at different frame rates.
                    lastView.ambientSeconds = float(std::min(frames, firstLavaLightFrame)) / 60.f;
                    // Keep the same grazing view and sky time at the two slider limits and default.
                    if (frames >= 237 && frames <= 239)
                    {
                        lastView.ambientSeconds = 238.f / 60.f;
                        lastView.skyBrightness = float(frames - 237);
                    }
                    // Keep the original sight tests isolated. Then retreat behind the corner,
                    // hold the view through suspension, decay, revisit, restart and forget instantly.
                    if (frames == 485 || frames == 491)
                        fog.restart();
                    const bool instant = frames < 417 || frames == 487 || frames >= 489;
                    const double seconds = frames >= 434 && frames < 482 ? 1. / 6 : 0;
                    fog.advance(seconds, instant ? std::numeric_limits<float>::infinity() : 1.f);
                }
                else
                    fog.advance(played, menu.forgetRate());
                auto sight = visibility.update(glm::vec2(visible.ball.position), fog);
                // Drop a view during decay, on switching to instant mode and on restart at the same spot.
                if (rendererChecks && (frames == 435 || frames == 489 || frames == 491))
                    sight.polygon = {};
                if (menu.showVisibility() && validViewport)
                {
                    const auto projection =
                        makeBoardCamera(viewport->Size.x / viewport->Size.y, level, visible, lastView);
                    drawVisibilityOutline(sight, projection, scale);
                }
                if (captureFrames && capturedCheckFrame(frames))
                    captureNextFrame(checkFramePath(captureDirectory, frames));
                const bool presented = renderFrame(level, drawing, visible, lastView, sight);
                if (!presented)
                    frameTimings.reset();
                else if (measuring)
                    frameTimings.presented(SDL_GetTicksNS());
#ifdef __ANDROID__
                if (presented && !smoke)
                {
                    // Cap Android to 30 FPS (two 60 Hz VSync intervals) to avoid alternating
                    // 16.7 / 33.3 ms judder under FIFO present mode while frames run 19-28 ms.
                    const Uint64 after = SDL_GetTicksNS();
                    if (nextFrameNs == 0 || after >= nextFrameNs)
                        nextFrameNs = after + frameIntervalNs;
                    else
                    {
                        SDL_DelayNS(nextFrameNs - after);
                        nextFrameNs += frameIntervalNs;
                    }
                }
                else
                    nextFrameNs = 0;
#endif
                if (loadCheckStart)
                {
                    SDL_Log("Seed 913 ready in %.1f ms, %u loading frames",
                            double(SDL_GetTicksNS() - loadCheckStart) / 1.e6, loadCheckFrames);
                    loadCheckStart = 0;
                }
                ++frames;
                if (rendererChecks && frames == 80)
                {
                    auto settings = simulation.level().physicsSettings();
                    settings.terrain = {2, 8};
                    loadCheckStart = SDL_GetTicksNS();
                    pendingBoard = loadBoard(simulation, settings, 913u);
                    previous = simulation.frame();
                    accumulator = 0;
                    SDL_SetWindowSize(window, 900, 700);
                }
                if (rendererChecks && frames == 160)
                {
                    shutdownRenderer();
                    haptics.stop();
                    shutdownRenderer();
                    rendererActive = false;
                }
                if (rendererChecks && frames == 321)
                {
                    // Slide past the short leg of an L. The sight cut should
                    // travel continuously across the straight, long leg.
                    LevelDefinition corner;
                    corner.halfSize = {8, 10};
                    corner.holes = {{{.7f, 3.1f}, .86f}};
                    auto maze = std::make_shared<MazeLayout>();
                    maze->axes = {{{-1.5f, -.1f}, {-1.5f, 1.2f}}, {{-1.5f, 1.2f}, {3.5f, 1.2f}}};
                    corner.maze = maze;
                    simulation.reset(corner);
                    fog.restart();
                    drawing = BoardDrawing(simulation.mesh());
                    visibility = VisibilitySystem(*simulation.mesh());
                    previous = simulation.frame();
                }
                if (rendererChecks && (frames == 493 || frames == 861 || frames == firstPartitionFrame ||
                                       frames == firstLavaLightFrame))
                {
                    LevelDefinition flat;
                    flat.halfSize = {16, 20};
                    if (frames == 861)
                        flat.start = {-7.5f, 0};
                    flat.holes = {{{-5.f, 0.f}, 1.18f}}; // Outside the north-wall test view.
                    if (frames >= firstPartitionFrame)
                    {
                        auto maze = std::make_shared<MazeLayout>();
                        const float y = frames == firstLavaLightFrame ? 1.72f : 0.f;
                        if (frames == firstLavaLightFrame)
                            flat.holes = {{{0.f, 0.f}, 1.18f}};
                        maze->axes = {{{-3, y}, {3, y}}};
                        flat.maze = maze;
                    }
                    simulation.reset(flat);
                    fog.restart();
                    drawing = BoardDrawing(simulation.mesh());
                    // Show both sides only in this test so fog cannot hide a lighting leak.
                    visibility = frames >= firstPartitionFrame ? VisibilitySystem(flat.halfSize, {})
                                                               : VisibilitySystem(*simulation.mesh());
                    previous = simulation.frame();
                }
                if (rendererChecks && frames == firstHopFrame)
                    simulation.reset(simulation.level());
                if (rendererChecks && frames == 425)
                {
                    suspendRenderer();
                    rendererActive = false;
                }
                if (smoke && frames >= (rendererChecks ? rendererCheckFrames : 240u))
                    running = false;
            }
        }
        const bool validated = validationEnabled();
        shutdownRenderer();
        result = validationErrors() ? 2 : 0;
        if (rendererChecks && !validated)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Renderer checks need a Debug build and the Vulkan validation layer");
            result = 3;
        }
        else if (rendererChecks)
            SDL_Log("Renderer lifecycle checks completed: validation=%u", validationErrors());
    }
    catch (const std::exception& e)
    {
        shutdownRenderer();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        if (!smoke)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VulkanTest", e.what(), window);
        result = 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

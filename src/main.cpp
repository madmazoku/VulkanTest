#include "ball_haptics.h"
#include "board_simulation.h"
#include "display_location.h"
#include "game_menu.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "input.h"
#include "pinch_zoom.h"
#include "renderer.h"
#include "ui_input.h"
#include "visibility.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <exception>
#include <future>
#include <stdexcept>
#include <utility>
using namespace vt;

namespace
{
struct LoadedBoard
{
    BoardSimulation simulation;
    std::optional<BoardDrawing> drawing;
};

// Workers own their simulation copy. Vulkan, ImGui and the active run stay on the main thread.
auto loadBoard(BoardSimulation current, BoardPhysicsSettings settings, std::optional<std::uint32_t> seed)
{
    return std::async(std::launch::async,
                      [current = std::move(current), settings, seed]() mutable
                      {
                          const auto previousMesh = current.mesh();
                          if (seed)
                              current.reset(makeRandomLevel(*seed, settings));
                          else
                              current.restartWithPhysics(settings);
                          LoadedBoard result{std::move(current), std::nullopt};
                          if (result.simulation.mesh() != previousMesh)
                              result.drawing.emplace(result.simulation.mesh());
                          return result;
                      });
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
    for (int i = 1; i < argc; ++i)
    {
        if (std::strcmp(argv[i], "--smoke") == 0)
            smoke = true;
        if (std::strcmp(argv[i], "--renderer-checks") == 0)
            smoke = rendererChecks = true;
        if (std::strcmp(argv[i], "--show-visibility") == 0)
            showVisibility = true;
        if (std::strcmp(argv[i], "--preview-markers") == 0)
            previewMarkers = true;
    }
    previewMarkers |= rendererChecks;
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
        SDL_CreateWindow("VulkanTest - First Board", 1100, 820,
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
            GameMenu menu(showVisibility || rendererChecks);
            std::optional<VisibilitySystem> visibility;
            BoardSimulation simulation(previewMarkers ? makePrototypeLevel() : LevelDefinition{});
            BoardDrawing drawing(simulation.mesh());
            const auto defaultPhysics = simulation.level().physicsSettings();
            std::future<LoadedBoard> pendingBoard;
            if (!previewMarkers)
                pendingBoard = loadBoard(simulation, defaultPhysics, SDL_rand_bits());
            BoardView lastView;
            bool loadingFirstBoard = pendingBoard.valid();
            unsigned loadCheckFrames = 0;
            Uint64 loadCheckStart = 0;
            WorldFrame previous = simulation.frame();
            double accumulator = 0;
            float pendingLift = 0, peakRise = 0;
            bool running = true, background = false;
            float zoom = 1;
            bool initialZoomPending = true;
            PinchZoom pinch;
            bool touchPresent = hasDirectTouch();
            DisplayLocation display = DisplayLocation::Unknown;
            Uint64 nextDisplayCheck = 0;
            unsigned frames = 0;
            Uint64 last = SDL_GetTicksNS();
            while (running)
            {
                SDL_Event e;
                while (SDL_PollEvent(&e))
                {
                    // SDL also synthesizes a mouse button for the first touch. A field gesture must
                    // never arm an ImGui button, even if multiple finger samples arrive in one frame.
                    const bool fieldPress = e.type == SDL_EVENT_MOUSE_BUTTON_DOWN &&
                                            e.button.which == SDL_TOUCH_MOUSEID &&
                                            menu.touchOnField({e.button.x, e.button.y});
                    if (rendererActive && !fieldPress)
                        ImGui_ImplSDL3_ProcessEvent(&e);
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
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                        running = false;
                    if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_DID_ENTER_BACKGROUND)
                    {
                        haptics.stop();
                        background = true;
                        pinch.reset();
                        accumulator = 0;
                        pendingLift = 0;
                        rightDrag = RightDragOwner::None;
#ifdef __ANDROID__
                        if (rendererActive)
                        {
                            shutdownRenderer();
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
                    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_AC_BACK && !e.key.repeat)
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
                if (background)
                {
                    SDL_Delay(16);
                    continue;
                }
                if (rendererActive && rendererSurfaceLost())
                {
                    pinch.reset();
                    haptics.stop();
                    shutdownRenderer();
                    rendererActive = false;
                }
                if (!rendererActive)
                {
                    if (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED)
                    {
                        SDL_Delay(16);
                        continue;
                    }
#ifdef __ANDROID__
                    if (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
                    {
                        SDL_Delay(16);
                        continue;
                    }
#endif
                    if (!initRenderer(window))
                    {
                        SDL_Delay(16);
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
                    haptics.stop();
                    SDL_Delay(16);
                    continue;
                }
                const ImGuiViewport* viewport = ImGui::GetMainViewport();
                const bool validViewport = viewport->Size.x > 0 && viewport->Size.y > 0;
                if (pendingBoard.valid())
                {
                    if (pendingBoard.wait_for(std::chrono::seconds(0)) != std::future_status::ready)
                    {
                        haptics.stop();
                        accumulator = 0;
                        pendingLift = 0;
                        pinch.reset();
                        if (loadingFirstBoard)
                            ImGui::GetForegroundDrawList()->AddRectFilled(
                                viewport->Pos,
                                {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y},
                                IM_COL32(10, 16, 26, 255));
                        drawLoading(viewport->GetCenter(), scale);
                        lastView.ambientSeconds = float(double(now) / SDL_NS_PER_SECOND);
                        renderFrame(simulation.level(), drawing, simulation.frame(), lastView);
                        if (loadCheckStart)
                            ++loadCheckFrames;
                        continue;
                    }
                    try
                    {
                        auto next = pendingBoard.get();
                        loadingFirstBoard = false;
                        simulation = std::move(next.simulation);
                        if (next.drawing)
                        {
                            drawing = std::move(*next.drawing);
                            visibility.reset();
                        }
                        previous = simulation.frame();
                        accumulator = 0;
                        pendingLift = 0;
                        initialZoomPending = true;
                        dt = 0;
                        menu.close();
                    }
                    catch (const std::invalid_argument& error)
                    {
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
                ImGui::SetNextWindowBgAlpha(menu.open() ? 0.93f : 0.0f);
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
                    simulation.mesh()->maxTerrainSlope(), simulation.level().floorPatternSeed);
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
                    initialZoomPending = !validViewport;
                    if (validViewport)
                        zoom = defaultBoardZoom(viewport->Size.x, viewport->Size.y);
                    pinch.reset();
                    menu.close();
                }
                if (!pendingBoard.valid() && !menu.open() && focused && !toggledMenu && !reset)
                {
                    zoom = std::clamp(zoom + frame.zoomDelta, 0.65f, 1.9f);
                    float impactImpulse = 0;
                    if (!frame.available || frame.pressed(Action::Calibrate) || commands.chooseSource)
                        pendingLift = 0;
                    pendingLift = std::max(pendingLift, frame.liftSpeed);
                    accumulator += dt;
                    while (accumulator >= BoardSimulation::stepSeconds)
                    {
                        previous = simulation.frame();
                        const float liftSpeed = std::exchange(pendingLift, 0.f);
                        if (liftSpeed > 0)
                            SDL_Log("LIFT request=%.2f supported=%d", liftSpeed,
                                    int(previous.floorContact.has_value()));
                        const float stepImpulse = simulation.step(
                            frame.available ? glm::vec2(frame.tiltX, frame.tiltY) : glm::vec2(0),
                            input.maxAngleDegrees, frame.boardAcceleration, liftSpeed);
                        peakRise = std::max(peakRise, simulation.frame().riseAboveSupport);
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
                if (previewMarkers && !menu.open())
                    ImGui::TextDisabled("Marker preview");
                else
                    menu.status(frame, input.diagnostics(), simulation.frame(), camera, display,
                                touchPresent);
                menu.scrollByTouch();
                ImGui::End();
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
                if (previewMarkers)
                {
                    visible.activeCheckpoint = 0;
                    visible.chargingCheckpoint = 1;
                    visible.checkpointHold = .56f;
                    visible.ball.position = {0, 0,
                                             simulation.mesh()->floorHeight({0, 0}) + level.ball.radius};
                    visible.goal = GoalState::InGoal;
                    visible.goalHold = .64f;
                    visible.falling = false;
                }
                const CameraMode renderedCamera =
                    rendererChecks && frames >= 80 && frames < 160 ? CameraMode::BehindGlass : camera;
                lastView = {renderedCamera, zoom, viewingTilt, float(double(now) / SDL_NS_PER_SECOND)};
                if (menu.showVisibility() && validViewport)
                {
                    if (!visibility)
                        visibility.emplace(*simulation.mesh());
                    const auto sight = visibility->update(glm::vec2(visible.ball.position));
                    const auto projection =
                        makeBoardCamera(viewport->Size.x / viewport->Size.y, level, visible, lastView);
                    drawVisibilityOutline(sight, projection, scale);
                }
                renderFrame(level, drawing, visible, lastView);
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
                if (frames % 120 == 0)
                {
                    const auto& state = simulation.frame();
                    SDL_Log("INPUT source=%s available=%d tilt=%.3f,%.3f samples=%u,%u validation=%u "
                            "camera=%s display=%s zoom=%.3f respawns=%u checkpoint=%u risePeakR=%.2f",
                            sourceName(frame.source), frame.available, frame.tiltX, frame.tiltY,
                            input.diagnostics().accelSamples, input.diagnostics().gyroSamples,
                            validationErrors(), camera == CameraMode::BehindGlass ? "glass" : "tilt",
                            displayLocationName(display), zoom, state.respawns,
                            state.activeCheckpoint ? static_cast<unsigned>(*state.activeCheckpoint + 1) : 0u,
                            peakRise / simulation.level().ball.radius);
                    peakRise = 0;
                }
                if (smoke && frames >= 240)
                    running = false;
            }
        }
        if (rendererActive)
            shutdownRenderer();
        result = validationErrors() ? 2 : 0;
        if (rendererChecks)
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

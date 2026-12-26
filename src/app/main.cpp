#include "app/ball_haptics.h"
#include "app/board_loader.h"
#include "app/game_session.h"
#include "app/launch_options.h"
#include "app/renderer_checks.h"
#include "app/touch_routing.h"
#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "input/input_system.h"
#include "input/pinch_zoom.h"
#include "render/renderer.h"
#include "ui/display_location.h"
#include "ui/frame_timings.h"
#include "ui/game_menu.h"
#include "ui/ui_input.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <bit>
#include <cmath>
#include <exception>
#include <optional>
#include <stdexcept>
#include <string>
using namespace vt;

namespace
{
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
} // namespace

int main(int argc, char** argv)
{
    const LaunchOptions options = parseLaunchOptions(argc, argv);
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
        SDL_CreateWindow(options.previewSky ? "VulkanTest - Sky" : "VulkanTest - First Board", 1100, 820,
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
        std::optional<RendererChecks> checks;
        if (options.rendererChecks)
        {
            shutdownRenderer();
            checks.emplace(options.captureDirectory);
        }
        if (checks && !options.captureDirectory.empty())
        {
            if (!SDL_CreateDirectory(options.captureDirectory.c_str()))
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
            GameMenu menu(options.showVisibility, options.showMeasurements, options.heatHaze,
                          options.wireframe);
            FrameTimings frameTimings;
            GameSession session(options.previewMarkers ? makePrototypeLevel() : LevelDefinition{});
            const auto defaultPhysics = session.level().physicsSettings();
            BoardLoader loader;
            if (!options.previewMarkers && !options.previewSky)
                loader.start(session.simulation(), defaultPhysics, SDL_rand_bits());
            BoardView lastView;
            lastView.heatHaze = options.heatHaze;
            bool loadingFirstBoard = loader.loading();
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
                bool suppressLift = background || loader.loading() || !rendererActive;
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
                    if (options.previewSky && e.type == SDL_EVENT_KEY_DOWN &&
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
                        session.dropPendingInput();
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
                        !loader.loading())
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
                if (background || !rendererActive || rendererSurfaceLost() || loader.loading())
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
                const uint32_t minimumImages = checks ? checks->minimumImages() : 2;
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
                if (options.previewSky)
                {
                    lastView.skyOnly = true;
                    lastView.heatHaze = false;
                    lastView.ambientSeconds =
                        options.smoke ? float(frames) / 60.f : float(double(now) / SDL_NS_PER_SECOND);
                    renderFrame(session.level(), session.drawing(), session.simulation().frame(), lastView,
                                {});
                    if (options.smoke && ++frames >= 480)
                        running = false;
                    continue;
                }
                const ImGuiViewport* viewport = ImGui::GetMainViewport();
                const bool validViewport = viewport->Size.x > 0 && viewport->Size.y > 0;
                if (loader.loading())
                {
                    // Presses made on the loading screen must not act on the new board.
                    input.discardPending();
                    pinch.reset();
                    if (!loader.ready())
                    {
                        haptics.stop();
                        session.dropPendingInput();
                        if (loadingFirstBoard)
                            ImGui::GetForegroundDrawList()->AddRectFilled(
                                viewport->Pos,
                                {viewport->Pos.x + viewport->Size.x, viewport->Pos.y + viewport->Size.y},
                                IM_COL32(10, 16, 26, 255));
                        drawLoading(viewport->GetCenter(), scale);
                        lastView.ambientSeconds = float(double(now) / SDL_NS_PER_SECOND);
                        const auto& world = session.simulation().frame();
                        renderFrame(session.level(), session.drawing(), world, lastView,
                                    session.look(glm::vec2(world.ball.position)));
                        if (checks)
                            checks->countLoadingFrame();
                        continue;
                    }
                    // If even the first load fails, play continues on the default board.
                    loadingFirstBoard = false;
                    try
                    {
                        session.adopt(loader.take());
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
                const auto commands =
                    menu.controls(scale, input.requestedSource(), input.maxAngleDegrees,
                                  session.simulation().frame().goal, session.level().physicsSettings(),
                                  defaultPhysics, session.simulation().mesh()->maxTerrainSlope(),
                                  session.level().floorPatternSeed, touchPresent);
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
                    loader.start(session.simulation(), session.level().physicsSettings(), SDL_rand_bits());
                else if (commands.restartWithPhysics)
                    loader.start(session.simulation(), *commands.restartWithPhysics);
                else if (reset)
                    session.restart();
                if (reset)
                {
                    session.fog().restart();
                    initialZoomPending = !validViewport;
                    if (validViewport)
                        zoom = defaultBoardZoom(viewport->Size.x, viewport->Size.y);
                    pinch.reset();
                    menu.close();
                }
                const auto previousTick = session.simulation().frame().tick;
                // The checks script every pose. A connected controller must not move the ball.
                if (checks)
                    checks->simulate(session);
                else if (!loader.loading() && !menu.open() && focused && !toggledMenu && !reset)
                {
                    zoom = std::clamp(zoom + frame.zoomDelta, 0.65f, 1.9f);
                    const float impactImpulse = session.advance(frame, input.maxAngleDegrees, dt,
                                                                !suppressLift && !commands.chooseSource);
                    if (menu.vibrationEnabled() && running && !options.smoke && !options.previewMarkers)
                        haptics.update(frame, session.simulation().frame(), session.level(), impactImpulse,
                                       SDL_NS_TO_MS(now));
                    else
                        haptics.stop();
                }
                else
                {
                    haptics.stop();
                    session.hold();
                }

                // A dock can change the physical output while Gamescope retains its logical display.
                if ((frame.builtInMotion || menu.open()) && now >= nextDisplayCheck)
                {
                    display = windowDisplayLocation(window);
                    nextDisplayCheck = now + SDL_NS_PER_SECOND;
                }
                const CameraMode camera = resolveCamera(menu.cameraChoice(), frame.builtInMotion, display);
                // Automated smoke windows may never acquire input focus.
                const bool measuring = menu.showMeasurements() && !menu.open() &&
                                       (focused || options.smoke) && !loader.loading() && !reset &&
                                       !toggledMenu;
                if (!measuring)
                    frameTimings.reset();
                WorldFrame visible = session.interpolated();
                const bool sensorInput =
                    frame.source == InputSource::DeviceMotion || frame.source == InputSource::GamepadMotion;
                // A manually selected glass view can be previewed with a stick, mouse or keyboard.
                const glm::vec2 viewingTilt =
                    sensorInput ? glm::vec2(frame.physicalTilt.right, frame.physicalTilt.forward)
                                : visible.tiltRadians;
                const auto& level = session.level();
                if (checks)
                    checks->poseMarkers(visible, session);
                else if (options.previewMarkers)
                    poseMarkerPreview(visible, session);
                menu.status(frame, input.diagnostics(),
                            options.previewMarkers ? visible : session.simulation().frame(), level, camera,
                            display, touchPresent, frameTimings.stats(), options.previewMarkers);
                menu.scrollByTouch();
                ImGui::End();
                lastView = {camera,          zoom,
                            viewingTilt,     float(double(now) / SDL_NS_PER_SECOND),
                            menu.heatHaze(), menu.skyBrightness()};
                lastView.wireframe = menu.wireframe();
                if (checks)
                {
                    checks->poseScene(visible, lastView, level);
                    checks->advanceFog(session.fog());
                }
                else
                {
                    // The simulation tick stops in menus, in the background and after a win.
                    const double played = double(visible.tick - previousTick) * BoardSimulation::stepSeconds;
                    session.fog().advance(played, menu.forgetRate());
                }
                auto sight = session.look(glm::vec2(visible.ball.position));
                if (checks && checks->dropsSight())
                    sight.polygon = {};
                if (menu.showVisibility() && validViewport)
                {
                    const auto projection =
                        makeBoardCamera(viewport->Size.x / viewport->Size.y, level, visible, lastView);
                    drawVisibilityOutline(sight, projection, scale);
                }
                if (const auto path = checks ? checks->capturePath() : std::string(); !path.empty())
                    captureNextFrame(path);
                const bool presented = renderFrame(level, session.drawing(), visible, lastView, sight);
                if (!presented)
                    frameTimings.reset();
                else if (measuring)
                    frameTimings.presented(SDL_GetTicksNS());
#ifdef __ANDROID__
                if (presented && !options.smoke)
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
                ++frames;
                if (checks)
                {
                    const auto lifecycle = checks->finishFrame(session, loader, window);
                    if (lifecycle == RendererChecks::Lifecycle::Suspend)
                        suspendRenderer();
                    if (lifecycle == RendererChecks::Lifecycle::Shutdown)
                    {
                        // A second shutdown must be harmless.
                        shutdownRenderer();
                        haptics.stop();
                        shutdownRenderer();
                    }
                    if (lifecycle != RendererChecks::Lifecycle::Keep)
                        rendererActive = false;
                }
                constexpr unsigned smokeFrames = 240;
                if (checks ? checks->finished() : options.smoke && frames >= smokeFrames)
                    running = false;
            }
        }
        const bool validated = validationEnabled();
        shutdownRenderer();
        result = validationErrors() ? 2 : 0;
        if (options.rendererChecks && !validated)
        {
            SDL_LogError(SDL_LOG_CATEGORY_APPLICATION,
                         "Renderer checks need a Debug build and the Vulkan validation layer");
            result = 3;
        }
        else if (options.rendererChecks)
            SDL_Log("Renderer lifecycle checks completed: validation=%u", validationErrors());
    }
    catch (const std::exception& e)
    {
        shutdownRenderer();
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        if (!options.smoke)
            SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VulkanTest", e.what(), window);
        result = 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

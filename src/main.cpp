#include "imgui.h"
#include "imgui_impl_sdl3.h"
#include "input.h"
#include "renderer.h"
#include "vulkantest_version.h"
#include <SDL3/SDL.h>
#include <SDL3/SDL_main.h>
#include <algorithm>
#include <cmath>
#include <cstring>
#include <exception>
#include <numbers>
#include <vector>
using namespace vt;
namespace
{
void diagnostic(const char* title, const MotionDiagnostics& d)
{
    constexpr float degrees = 180 / std::numbers::pi_v<float>;
    ImGui::SeparatorText(title);
    ImGui::TextWrapped("%s", d.name.c_str());
    ImGui::Text("Accel: %s | Gyro: %s | Fresh: %s", d.hasAccel ? "yes" : "no", d.hasGyro ? "yes" : "no",
                d.ready ? "yes" : "no");
    ImGui::Text("Acceleration [m/s^2, includes gravity]");
    ImGui::Text("X %+7.3f   Y %+7.3f   Z %+7.3f", d.acceleration[0], d.acceleration[1], d.acceleration[2]);
    ImGui::Text("Angular velocity [rad/s]");
    ImGui::Text("X %+7.3f   Y %+7.3f   Z %+7.3f", d.angularVelocity[0], d.angularVelocity[1],
                d.angularVelocity[2]);
    ImGui::Text("Tilt [deg]: right %+.1f / forward %+.1f", d.tilt.right * degrees, d.tilt.forward * degrees);
    ImGui::Text("Samples A/G: %u / %u | age: %.2f / %.2f s", d.accelSamples, d.gyroSamples, d.accelAgeSeconds,
                d.gyroAgeSeconds);
}
} // namespace
int main(int argc, char** argv)
{
    bool smoke = false;
    for (int i = 1; i < argc; ++i)
        if (std::strcmp(argv[i], "--smoke") == 0)
            smoke = true;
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
        SDL_CreateWindow("VulkanTest - Input Lab", 1100, 820,
                         SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window)
    {
        SDL_Log("Window: %s", SDL_GetError());
        SDL_Quit();
        return 1;
    }
#ifdef __ANDROID__
    // Do not create a Vulkan surface while Android is showing the lock screen.
    while (!(SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS))
    {
        SDL_Event event;
        if (SDL_WaitEventTimeout(&event, 50) && event.type == SDL_EVENT_QUIT)
        {
            SDL_DestroyWindow(window);
            SDL_Quit();
            return 0;
        }
    }
#endif
    int result = 0;
    try
    {
        initRenderer(window);
        float scale = std::clamp(SDL_GetWindowDisplayScale(window), 1.0f, 3.0f);
        auto scaleUi = [&]()
        {
            ImGui::GetStyle().ScaleAllSizes(scale);
            ImGui::GetIO().FontGlobalScale = scale;
            ImGui::GetIO().IniFilename = nullptr;
        };
        scaleUi();
        bool rendererActive = true;
        {
            InputSystem input;
            bool running = true, settings = false, map = false, background = false;
            bool inputChoiceFailed = false;
            std::vector<InputSource> availableSources;
            float zoom = 1;
            unsigned frames = 0;
            Uint64 last = SDL_GetTicksNS();
            while (running)
            {
                SDL_Event e;
                while (SDL_PollEvent(&e))
                {
                    if (rendererActive)
                        ImGui_ImplSDL3_ProcessEvent(&e);
                    input.onEvent(e);
                    if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED)
                        running = false;
                    if (e.type == SDL_EVENT_WILL_ENTER_BACKGROUND || e.type == SDL_EVENT_DID_ENTER_BACKGROUND)
                    {
                        background = true;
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
                    if (e.type == SDL_EVENT_KEY_DOWN && e.key.key == SDLK_AC_BACK)
                        running = false;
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
                    initRenderer(window);
                    scaleUi();
                    rendererActive = true;
                    SDL_Log("Vulkan resumed");
                }
                if (!beginRendererFrame(window))
                {
                    SDL_Delay(16);
                    continue;
                }
                auto& io = ImGui::GetIO();
                InputContext context{io.WantCaptureKeyboard, io.WantCaptureMouse,
                                     (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS) != 0};
                // Panel covers window; right-drag remains reserved for virtual tilt.
                context.captureMouse = io.WantCaptureMouse && !ImGui::IsMouseDown(ImGuiMouseButton_Right);
                InputFrame frame = input.poll(dt, context);
                if (frame.pressed(Action::Quit))
                    running = false;
                if (frame.pressed(Action::Settings))
                    settings = !settings;
                if (frame.pressed(Action::Map))
                    map = !map;
                zoom = std::clamp(zoom + frame.zoomDelta, 0.5f, 2.0f);
                const ImGuiViewport* viewport = ImGui::GetMainViewport();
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
                ImGui::Begin("Input lab", nullptr,
                             ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                 ImGuiWindowFlags_NoSavedSettings);
                ImGui::TextColored(ImVec4(0.35f, 0.85f, 1, 1), "VULKAN / INPUT LAB");
                ImGui::Text("Version: %s", VULKANTEST_VERSION_STRING);
                ImGui::TextWrapped("GPU: %s", gpuName());
                if (validationEnabled())
                    ImGui::Text("%.0f FPS | Validation errors: %u", io.Framerate, validationErrors());
                else
                    ImGui::Text("%.0f FPS | Validation layer: disabled", io.Framerate);
                ImGui::TextWrapped("Active: %s | %s", sourceName(frame.source),
                                   frame.available ? "AVAILABLE" : "NO FRESH INPUT");
                if (ImGui::Button("Calibrate / neutral", ImVec2(0, 36 * scale)))
                    input.trigger(Action::Calibrate);
                ImGui::SameLine();
                if (ImGui::Button("Settings", ImVec2(0, 36 * scale)))
                    input.trigger(Action::Settings);
                if (settings)
                {
                    const auto requested = input.requestedSource();
                    const char* label = requested ? sourceName(*requested) : "Auto";
                    if (ImGui::BeginCombo("Input source", label))
                    {
                        if (ImGui::IsWindowAppearing())
                            availableSources = availableSdlInputSources();
                        if (ImGui::Selectable("Auto", !requested))
                            inputChoiceFailed = !input.selectSource(std::nullopt);
                        for (const auto source : availableSources)
                        {
                            if (ImGui::Selectable(sourceName(source), requested == source))
                                inputChoiceFailed = !input.selectSource(source);
                        }
                        ImGui::EndCombo();
                    }
                    if (inputChoiceFailed)
                        ImGui::TextWrapped(
                            "Source unavailable. Current input kept; connect the device and retry.");
                    ImGui::TextWrapped(
                        "One active source. Device loss restores Auto. Choice lasts until exit.");
                    ImGui::SliderFloat("Full tilt (deg)", &input.maxAngleDegrees, 5, 60, "%.0f");
                }
                ImGui::Text("Tilt X %+.3f | Tilt Y %+.3f | Zoom %.2f", frame.tiltX, frame.tiltY, zoom);
                float width = ImGui::GetContentRegionAvail().x;
                float height = std::clamp(viewport->WorkSize.y * 0.22f, 120.0f * scale, 220.0f * scale);
                ImVec2 p = ImGui::GetCursorScreenPos(), end{p.x + width, p.y + height};
                auto* draw = ImGui::GetWindowDrawList();
                draw->AddRectFilled(p, end, IM_COL32(14, 25, 41, 255), 12 * scale);
                ImVec2 center{p.x + width * 0.5f, p.y + height * 0.5f};
                draw->AddLine(ImVec2(center.x, p.y + 12), ImVec2(center.x, end.y - 12),
                              IM_COL32(55, 75, 95, 255));
                draw->AddLine(ImVec2(p.x + 12, center.y), ImVec2(end.x - 12, center.y),
                              IM_COL32(55, 75, 95, 255));
                float radius = 12 * scale;
                ImVec2 ball{center.x + frame.tiltX * (width * 0.5f - radius - 10),
                            center.y - frame.tiltY * (height * 0.5f - radius - 10)};
                draw->AddCircleFilled(ball, radius,
                                      frame.available ? IM_COL32(80, 220, 240, 255)
                                                      : IM_COL32(120, 120, 120, 255));
                ImGui::Dummy(ImVec2(width, height));
                if (ImGui::Button(map ? "Hide map action" : "Map action"))
                    input.trigger(Action::Map);
                ImGui::SameLine();
                if (ImGui::Button("Zoom -"))
                    input.addZoom(-0.1f);
                ImGui::SameLine();
                if (ImGui::Button("Zoom +"))
                    input.addZoom(0.1f);
                if (map)
                    ImGui::TextWrapped("Map action received. No game map in this diagnostic yet.");
                diagnostic("ACTIVE DEVICE", input.diagnostics());
                ImGui::SeparatorText("BINDINGS");
                ImGui::TextWrapped("Selected device only. Keyboard: C/Space neutral, Esc settings, M map, "
                                   "E/R zoom, Q quit. Controller: Cross neutral, Options settings, Create "
                                   "map, R1/L1 zoom. Mouse: right-drag, wheel, screen buttons.");
                ImGui::TextWrapped("Tilt is relative to neutral; no absolute position or yaw. Keep still for "
                                   "calibration. Phone axes stay portrait.");
                ImGui::End();
                renderFrame();
                ++frames;
                if (frames % 120 == 0)
                    SDL_Log("INPUT source=%s available=%d tilt=%.3f,%.3f samples=%u,%u validation=%u",
                            sourceName(frame.source), frame.available, frame.tiltX, frame.tiltY,
                            input.diagnostics().accelSamples, input.diagnostics().gyroSamples,
                            validationErrors());
                if (smoke && frames >= 240)
                    running = false;
            }
        }
        result = validationErrors() ? 2 : 0;
        if (rendererActive)
            shutdownRenderer();
    }
    catch (const std::exception& e)
    {
        SDL_LogError(SDL_LOG_CATEGORY_APPLICATION, "%s", e.what());
        SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "VulkanTest", e.what(), window);
        result = 1;
    }
    SDL_DestroyWindow(window);
    SDL_Quit();
    return result;
}

#include "input/input_system.h"
#include "input/strategies/mouse_input.h"
#include "ui/ui_input.h"
#include "ui_checks.h"
#include <SDL3/SDL.h>
#include <cmath>

namespace vt::checks
{
void uiInputChecks()
{
    ImGui::CreateContext();
    auto& io = ImGui::GetIO();
    io.IniFilename = nullptr;
    io.DisplaySize = {800, 600};
    io.ConfigInputTrickleEventQueue = false;
    io.DeltaTime = 1.0f / 60;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    InputSystem input([](auto) { return std::make_unique<MouseInput>(); });
    RightDragOwner dragOwner = RightDragOwner::None;
    InputContext context;
    auto frame = [&](float x, float y, bool popup, bool closePopup = false)
    {
        io.AddMousePosEvent(x, y);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Input panel", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::Button("Interactive widget", {150, 35});
        ControlsUse controls{ImGui::IsItemHovered(), ImGui::IsItemActive()};
        ImGui::Dummy({400, 300});
        if (popup)
            ImGui::OpenPopup("Sources");
        if (ImGui::BeginPopup("Sources"))
        {
            controls.hovered = true;
            ImGui::TextUnformatted("Input choices");
            if (closePopup)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.y = 1;
        input.onEvent(wheel);
        context = uiInputContext(true, dragOwner, controls);
        const auto result = input.poll(0.016f, context);
        ImGui::End();
        ImGui::Render();
        return result;
    };
    const auto initial = frame(400, 400, false);
    expectEqual(initial.source, InputSource::Mouse, "first sampled source is the selected source");
    auto background = frame(400, 400, false);
    expect(io.WantCaptureMouse && std::abs(background.zoomDelta - 0.12f) < 1e-5f,
           "full-screen panel background passes wheel zoom despite WantCaptureMouse");
    SDL_Event drag{};
    drag.type = SDL_EVENT_MOUSE_MOTION;
    drag.motion.state = SDL_BUTTON_RMASK;
    drag.motion.xrel = 50;
    input.onEvent(drag);
    expect(frame(400, 400, false).tilt.x > 0, "short right drag is kept without a held ImGui mouse button");
    expectEqual(frame(20, 20, false).zoomDelta, 0, "interactive widget consumes wheel input");
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    input.onEvent(click);
    expect(frame(400, 400, false).pressed(Action::Hop) && !frame(400, 400, false).pressed(Action::Hop),
           "one left click on the field issues one hop");
    input.onEvent(click);
    expect(!frame(20, 20, false).pressed(Action::Hop) && !frame(400, 400, false).pressed(Action::Hop),
           "clicking a HUD control cannot arm a later hop");
    click.button.which = SDL_TOUCH_MOUSEID;
    input.onEvent(click);
    expect(!frame(400, 400, false).pressed(Action::Hop), "a pinch cannot synthesize a mouse hop");
    click.button.which = 0;
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    input.onEvent(drag);
    const auto started = frame(400, 400, false);
    expectEqual(dragOwner, RightDragOwner::Input, "right drag starts on the background");
    input.onEvent(drag);
    const auto crossed = frame(20, 20, false);
    expect(crossed.tilt.x > started.tilt.x && crossed.zoomDelta == 0,
           "input-owned right drag crosses a widget while wheel stays captured");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    frame(400, 400, false);
    expectEqual(dragOwner, RightDragOwner::None, "release clears right-drag ownership");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    const auto uiStarted = frame(20, 20, false);
    input.onEvent(drag);
    expect(frame(400, 400, false).tilt.x == uiStarted.tilt.x && dragOwner == RightDragOwner::Ui,
           "right drag started over UI stays captured after leaving the widget");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    frame(400, 400, false);
    input.onEvent(click);
    const auto popup = frame(400, 400, true);
    expect(popup.zoomDelta == 0 && !popup.pressed(Action::Hop), "open popup consumes wheel and hop");
    expectEqual(frame(400, 400, false, true).zoomDelta, 0,
                "popup selection/close frame still captures wheel");

    frame(400, 400, false);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame(400, 400, false);
    const auto fieldHeld = frame(400, 400, false);
    expect(io.WantCaptureKeyboard && !context.captureKeyboard && fieldHeld.zoomDelta > 0,
           "holding the left button on the field leaves the keyboard and wheel to the game");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frame(20, 20, false);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    frame(20, 20, false);
    const auto widgetHeld = frame(400, 400, false);
    expect(context.captureKeyboard && widgetHeld.zoomDelta == 0,
           "a held widget keeps the keyboard and wheel after the pointer leaves it");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    frame(400, 400, false);
    expect(!context.captureKeyboard, "releasing the widget returns the keyboard to the game");
    ImGui::DestroyContext();
}
} // namespace vt::checks

#include "input/input_system.h"
#include "input/strategies/mouse_input.h"
#include "ui/ui_input.h"
#include "ui_checks.h"
#include <SDL3/SDL.h>
#include <cmath>

namespace vt::checks
{
namespace
{
class InputPanel
{
  public:
    InputPanel()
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
    }
    ~InputPanel()
    {
        ImGui::DestroyContext();
    }
    InputSystem input{[](auto) { return std::make_unique<MouseInput>(); }};
    RightDragOwner dragOwner = RightDragOwner::None;
    InputContext context;
    InputFrame frame(float x, float y, bool popup, bool closePopup = false)
    {
        auto& io = ImGui::GetIO();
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
    }
};

void fieldInputChecks()
{
    InputPanel panel;
    auto& io = ImGui::GetIO();
    const auto initial = panel.frame(400, 400, false);
    expectEqual(initial.source, InputSource::Mouse, "first sampled source is the selected source");
    auto background = panel.frame(400, 400, false);
    expect(io.WantCaptureMouse && std::abs(background.zoomDelta - 0.12f) < 1e-5f,
           "full-screen panel background passes wheel zoom despite WantCaptureMouse");
    SDL_Event drag{};
    drag.type = SDL_EVENT_MOUSE_MOTION;
    drag.motion.state = SDL_BUTTON_RMASK;
    drag.motion.xrel = 50;
    panel.input.onEvent(drag);
    expect(panel.frame(400, 400, false).tilt.x > 0,
           "short right drag is kept without a held ImGui mouse button");
    expectEqual(panel.frame(20, 20, false).zoomDelta, 0, "interactive widget consumes wheel input");
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    panel.input.onEvent(click);
    expect(panel.frame(400, 400, false).pressed(Action::Hop) &&
               !panel.frame(400, 400, false).pressed(Action::Hop),
           "one left click on the field issues one hop");
    panel.input.onEvent(click);
    expect(!panel.frame(20, 20, false).pressed(Action::Hop) &&
               !panel.frame(400, 400, false).pressed(Action::Hop),
           "clicking a HUD control cannot arm a later hop");
    click.button.which = SDL_TOUCH_MOUSEID;
    panel.input.onEvent(click);
    expect(!panel.frame(400, 400, false).pressed(Action::Hop), "a pinch cannot synthesize a mouse hop");
}

void rightDragChecks()
{
    InputPanel panel;
    auto& io = ImGui::GetIO();
    panel.frame(400, 400, false);
    SDL_Event drag{};
    drag.type = SDL_EVENT_MOUSE_MOTION;
    drag.motion.state = SDL_BUTTON_RMASK;
    drag.motion.xrel = 50;
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    panel.input.onEvent(drag);
    const auto started = panel.frame(400, 400, false);
    expectEqual(panel.dragOwner, RightDragOwner::Input, "right drag starts on the background");
    panel.input.onEvent(drag);
    const auto crossed = panel.frame(20, 20, false);
    expect(crossed.tilt.x > started.tilt.x && crossed.zoomDelta == 0,
           "input-owned right drag crosses a widget while wheel stays captured");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    panel.frame(400, 400, false);
    expectEqual(panel.dragOwner, RightDragOwner::None, "release clears right-drag ownership");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    const auto uiStarted = panel.frame(20, 20, false);
    panel.input.onEvent(drag);
    expect(panel.frame(400, 400, false).tilt.x == uiStarted.tilt.x && panel.dragOwner == RightDragOwner::Ui,
           "right drag started over UI stays captured after leaving the widget");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    panel.frame(400, 400, false);
}

void popupAndKeyboardChecks()
{
    InputPanel panel;
    auto& io = ImGui::GetIO();
    panel.frame(400, 400, false);
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    panel.input.onEvent(click);
    const auto popup = panel.frame(400, 400, true);
    expect(popup.zoomDelta == 0 && !popup.pressed(Action::Hop), "open popup consumes wheel and hop");
    expectEqual(panel.frame(400, 400, false, true).zoomDelta, 0,
                "popup selection/close frame still captures wheel");

    panel.frame(400, 400, false);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    panel.frame(400, 400, false);
    const auto fieldHeld = panel.frame(400, 400, false);
    expect(io.WantCaptureKeyboard && !panel.context.captureKeyboard && fieldHeld.zoomDelta > 0,
           "holding the left button on the field leaves the keyboard and wheel to the game");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    panel.frame(20, 20, false);
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    panel.frame(20, 20, false);
    const auto widgetHeld = panel.frame(400, 400, false);
    expect(panel.context.captureKeyboard && widgetHeld.zoomDelta == 0,
           "a held widget keeps the keyboard and wheel after the pointer leaves it");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    panel.frame(400, 400, false);
    expect(!panel.context.captureKeyboard, "releasing the widget returns the keyboard to the game");
}
} // namespace

void uiInputChecks()
{
    fieldInputChecks();
    rightDragChecks();
    popupAndKeyboardChecks();
}
} // namespace vt::checks

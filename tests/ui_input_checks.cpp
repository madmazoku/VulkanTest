#include "input.h"
#include "input/strategies/mouse_input.h"
#include "ui_input.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>

int main()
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
    vt::InputSystem input([](auto) { return std::make_unique<vt::MouseInput>(); });
    vt::RightDragOwner dragOwner = vt::RightDragOwner::None;
    int failures = 0;
    auto check = [&](bool ok, const char* label)
    {
        if (!ok)
        {
            std::fprintf(stderr, "FAIL: %s\n", label);
            ++failures;
        }
    };
    auto frame = [&](float x, float y, bool popup, bool closePopup = false)
    {
        io.AddMousePosEvent(x, y);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Input panel", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::Button("Interactive widget", {150, 35});
        bool controlsHovered = ImGui::IsItemHovered();
        ImGui::Dummy({400, 300});
        if (popup)
            ImGui::OpenPopup("Sources");
        if (ImGui::BeginPopup("Sources"))
        {
            controlsHovered = true;
            ImGui::TextUnformatted("Input choices");
            if (closePopup)
                ImGui::CloseCurrentPopup();
            ImGui::EndPopup();
        }
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.y = 1;
        input.onEvent(wheel);
        const auto result = input.poll(0.016f, vt::uiInputContext(true, dragOwner, controlsHovered));
        ImGui::End();
        ImGui::Render();
        return result;
    };
    const auto initial = frame(400, 400, false);
    check(initial.source == vt::InputSource::Mouse, "first sampled source is the selected source");
    auto background = frame(400, 400, false);
    check(io.WantCaptureMouse && std::abs(background.zoomDelta - 0.12f) < 1e-5f,
          "full-screen panel background passes wheel zoom despite WantCaptureMouse");
    SDL_Event drag{};
    drag.type = SDL_EVENT_MOUSE_MOTION;
    drag.motion.state = SDL_BUTTON_RMASK;
    drag.motion.xrel = 50;
    input.onEvent(drag);
    check(frame(400, 400, false).tiltX > 0, "short right drag is kept without a held ImGui mouse button");
    check(frame(20, 20, false).zoomDelta == 0, "interactive widget consumes wheel input");
    SDL_Event click{};
    click.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
    click.button.button = SDL_BUTTON_LEFT;
    input.onEvent(click);
    check(frame(400, 400, false).pressed(vt::Action::Hop) && !frame(400, 400, false).pressed(vt::Action::Hop),
          "one left click on the field issues one hop");
    input.onEvent(click);
    check(!frame(20, 20, false).pressed(vt::Action::Hop) && !frame(400, 400, false).pressed(vt::Action::Hop),
          "clicking a HUD control cannot arm a later hop");
    click.button.which = SDL_TOUCH_MOUSEID;
    input.onEvent(click);
    check(!frame(400, 400, false).pressed(vt::Action::Hop), "a pinch cannot synthesize a mouse hop");
    click.button.which = 0;
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    input.onEvent(drag);
    const auto started = frame(400, 400, false);
    check(dragOwner == vt::RightDragOwner::Input, "right drag starts on the background");
    input.onEvent(drag);
    const auto crossed = frame(20, 20, false);
    check(crossed.tiltX > started.tiltX && crossed.zoomDelta == 0,
          "input-owned right drag crosses a widget while wheel stays captured");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    frame(400, 400, false);
    check(dragOwner == vt::RightDragOwner::None, "release clears right-drag ownership");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, true);
    const auto uiStarted = frame(20, 20, false);
    input.onEvent(drag);
    check(frame(400, 400, false).tiltX == uiStarted.tiltX && dragOwner == vt::RightDragOwner::Ui,
          "right drag started over UI stays captured after leaving the widget");
    io.AddMouseButtonEvent(ImGuiMouseButton_Right, false);
    frame(400, 400, false);
    input.onEvent(click);
    const auto popup = frame(400, 400, true);
    check(popup.zoomDelta == 0 && !popup.pressed(vt::Action::Hop), "open popup consumes wheel and hop");
    check(frame(400, 400, false, true).zoomDelta == 0, "popup selection/close frame still captures wheel");
    ImGui::DestroyContext();
    std::printf("UI input checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

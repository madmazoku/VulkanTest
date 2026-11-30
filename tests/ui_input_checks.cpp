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
    io.DeltaTime = 1.0f / 60;
    unsigned char* pixels;
    int width, height;
    io.Fonts->GetTexDataAsRGBA32(&pixels, &width, &height);
    vt::InputSystem input([](auto) { return std::make_unique<vt::MouseInput>(); });
    int failures = 0;
    auto check = [&](bool ok, const char* label)
    {
        if (!ok)
        {
            std::fprintf(stderr, "FAIL: %s\n", label);
            ++failures;
        }
    };
    auto frame = [&](float x, float y, bool popup)
    {
        io.AddMousePosEvent(x, y);
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Input panel", nullptr,
                     ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoScrollWithMouse);
        ImGui::Button("Interactive widget", {150, 35});
        ImGui::Dummy({400, 300});
        if (popup)
            ImGui::OpenPopup("Sources");
        if (ImGui::BeginPopup("Sources"))
        {
            ImGui::TextUnformatted("Input choices");
            ImGui::EndPopup();
        }
        SDL_Event wheel{};
        wheel.type = SDL_EVENT_MOUSE_WHEEL;
        wheel.wheel.y = 1;
        input.onEvent(wheel);
        const auto result = input.poll(0.016f, vt::uiInputContext(true));
        ImGui::End();
        ImGui::Render();
        return result;
    };
    frame(400, 400, false);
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
    check(frame(400, 400, true).zoomDelta == 0, "open popup consumes wheel input");
    ImGui::DestroyContext();
    std::printf("UI input checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

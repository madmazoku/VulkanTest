#include "imgui.h"
#include "ui/game_menu.h"
#include "ui_checks.h"
#include <glm/vec2.hpp>
#include <optional>

namespace vt::checks
{
namespace
{
// The closed menu in a window of its own, without a renderer.
class MenuScreen
{
  public:
    MenuScreen()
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
    ~MenuScreen()
    {
        ImGui::DestroyContext();
    }

    MenuCommands frame(bool finished = false)
    {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Board controls", nullptr, ImGuiWindowFlags_NoDecoration);
        ControlsView view;
        view.hasTouch = true;
        view.finished = finished;
        const auto commands = menu.controls(view);
        ImGui::End();
        ImGui::EndFrame();
        return commands;
    }
    // Touches the screen in a grid until a button gives the wanted command.
    template <typename Wanted> std::optional<glm::vec2> find(Wanted wanted)
    {
        for (float y = 4; y < 600; y += 8)
            for (float x = 4; x < 800; x += 8)
                if (!menu.touchOnField({x, y}))
                {
                    menu.pressByTouch({x, y});
                    if (wanted(frame()))
                        return glm::vec2(x, y);
                }
        return {};
    }

    GameMenu menu{MenuSettings{}};
};
} // namespace

void gameMenuChecks()
{
    MenuScreen screen;
    auto& menu = screen.menu;
    screen.frame();
    const auto hop = screen.find([](const MenuCommands& c) { return c.hop; });
    const auto toggle = screen.find([](const MenuCommands& c) { return c.toggle; });
    expect(hop && toggle, "A touch presses the game buttons without a mouse");
    if (!hop || !toggle)
        return;

    expect(!screen.frame().hop, "One touch gives one hop");
    menu.pressByTouch(*hop);
    menu.pressByTouch(*toggle);
    const auto both = screen.frame();
    expect(both.hop && both.toggle, "Two fingers press two buttons at once");

    menu.pressByTouch(*hop);
    menu.forgetTouches();
    expect(!screen.frame().hop, "An interruption forgets the touch");
    menu.pressByTouch(*hop);
    const auto finished = screen.frame(true);
    expect(!finished.hop && std::holds_alternative<std::monostate>(finished.board),
           "A late touch of Hop does not press the button that took its place");
    screen.frame();

    auto& io = ImGui::GetIO();
    io.AddMousePosEvent(hop->x, hop->y);
    screen.frame();
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, true);
    expect(screen.frame().hop, "Hop answers to the press of the mouse");
    expect(!screen.frame().hop, "Holding the mouse does not repeat the hop");
    io.AddMouseButtonEvent(ImGuiMouseButton_Left, false);
    expect(!screen.frame().hop, "Releasing the mouse does not hop again");

    menu.toggle();
    menu.pressByTouch(*hop);
    menu.toggle();
    expect(!screen.frame().hop, "The open menu leaves touches to ImGui");
}
} // namespace vt::checks

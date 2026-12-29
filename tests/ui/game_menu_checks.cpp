#include "imgui.h"
#include "ui/game_menu.h"
#include "ui_checks.h"
#include <glm/vec2.hpp>
#include <limits>
#include <optional>

namespace vt::checks
{
namespace
{
ControlsView touchscreen()
{
    ControlsView view;
    view.hasTouch = true;
    return view;
}

ControlsView finishedRun()
{
    auto view = touchscreen();
    view.finished = true;
    return view;
}

// The menu in a window of its own, without a renderer.
class MenuScreen
{
  public:
    explicit MenuScreen(MenuSettings initial = {}) : menu(initial)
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

    MenuCommands frame(const ControlsView& view = touchscreen())
    {
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Board controls", nullptr, ImGuiWindowFlags_NoDecoration);
        const auto commands = menu.controls(view);
        ImGui::End();
        ImGui::EndFrame();
        return commands;
    }
    // Touches the screen in a grid until a button gives the wanted command.
    template <typename Wanted>
    std::optional<glm::vec2> find(Wanted wanted, const ControlsView& view = touchscreen())
    {
        for (float y = 4; y < 600; y += 8)
            for (float x = 4; x < 800; x += 8)
                if (!menu.touchOnField({x, y}))
                {
                    menu.pressByTouch({x, y});
                    if (wanted(frame(view)))
                        return glm::vec2(x, y);
                }
        return {};
    }

    void moveMouse(glm::vec2 point)
    {
        ImGui::GetIO().AddMousePosEvent(point.x, point.y);
    }
    void holdMouse(bool down)
    {
        ImGui::GetIO().AddMouseButtonEvent(ImGuiMouseButton_Left, down);
    }

    GameMenu menu;
};

bool wantsHop(const MenuCommands& commands)
{
    return commands.hop;
}
bool wantsMenu(const MenuCommands& commands)
{
    return commands.toggle;
}
bool wantsLayout(const MenuCommands& commands)
{
    return std::holds_alternative<NewLayout>(commands.board);
}

void buttonSetChecks()
{
    MenuScreen screen;
    const ControlsView desktop{};
    screen.frame(desktop);
    expect(!screen.find(wantsHop, desktop), "Without a touchscreen there is no Hop button");
    expect(screen.find([](const MenuCommands& c) { return c.calibrate; }, desktop).has_value(),
           "The neutral position can be set during play");
    expect(!screen.find(wantsLayout, desktop), "A run in progress offers no next layout");
    screen.frame(finishedRun());
    expect(screen.find(wantsLayout, finishedRun()) && !screen.find(wantsHop, finishedRun()),
           "A finished run offers the next layout instead of a hop");
}

void openMenuChecks()
{
    MenuScreen screen;
    auto& menu = screen.menu;
    const glm::vec2 field{400, 500};
    expect(!menu.touchOnField(field), "Nothing is known about the screen before the first frame");
    screen.frame();
    expect(menu.touchOnField(field), "The rest of the screen belongs to the field");
    const auto button = screen.find(wantsMenu);
    expect(button.has_value(), "The menu has a button");
    if (!button)
        return;

    screen.moveMouse(*button);
    screen.frame();
    screen.holdMouse(true);
    expect(!screen.frame().toggle, "The menu waits for the release of the button");
    screen.moveMouse(field);
    screen.frame();
    screen.holdMouse(false);
    expect(!screen.frame().toggle, "Sliding off the button cancels the press");

    menu.toggle();
    screen.frame();
    expect(menu.open() && !menu.touchOnField(field), "The open menu covers the field");
    screen.moveMouse(*button);
    screen.frame();
    screen.holdMouse(true);
    screen.frame();
    screen.holdMouse(false);
    const auto resumed = screen.frame();
    expect(resumed.toggle && !resumed.hop, "The same place resumes the game");
    menu.toggle();
    screen.frame();
    expect(!menu.open() && menu.touchOnField(field), "The closed menu returns the field");
}

void touchChecks()
{
    MenuScreen screen;
    auto& menu = screen.menu;
    screen.frame();
    const auto hop = screen.find(wantsHop);
    const auto toggle = screen.find(wantsMenu);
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
    const auto finished = screen.frame(finishedRun());
    expect(!finished.hop && std::holds_alternative<std::monostate>(finished.board),
           "A late touch of Hop does not press the button that took its place");
    screen.frame();

    screen.moveMouse(*hop);
    screen.frame();
    screen.holdMouse(true);
    expect(screen.frame().hop, "Hop answers to the press of the mouse");
    expect(!screen.frame().hop, "Holding the mouse does not repeat the hop");
    screen.holdMouse(false);
    expect(!screen.frame().hop, "Releasing the mouse does not hop again");

    menu.toggle();
    menu.pressByTouch(*hop);
    menu.toggle();
    expect(!screen.frame().hop, "The open menu leaves touches to ImGui");
}
void forgetRateChecks()
{
    for (float rate : {.4f, -1.f, std::numeric_limits<float>::infinity()})
    {
        MenuSettings settings;
        settings.forgetRate = rate;
        MenuScreen screen(settings);
        screen.menu.toggle();
        ImGui::NewFrame();
        ImGui::SetNextWindowPos({0, 0});
        ImGui::SetNextWindowSize({800, 600});
        ImGui::Begin("Board controls", nullptr, ImGuiWindowFlags_NoDecoration);
        ImGui::GetStateStorage()->SetInt(ImGui::GetID("Visualization"), 1);
        screen.menu.controls(touchscreen());
        ImGui::End();
        ImGui::EndFrame();
    }
}
} // namespace

void gameMenuChecks()
{
    buttonSetChecks();
    openMenuChecks();
    touchChecks();
    forgetRateChecks();
}
} // namespace vt::checks

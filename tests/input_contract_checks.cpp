#include "input.h"
#include "input/strategies/keyboard_input.h"
#include "input/strategies/mouse_input.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <cstdio>

int checkInputStrategies();

int main()
{
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_SENSOR))
    {
        return 1;
    }
    int failures = checkInputStrategies();
    auto check = [&](bool success, const char* name)
    {
        if (!success)
        {
            std::fprintf(stderr, "FAIL: %s\n", name);
            ++failures;
        }
    };
    {
        vt::InputSystem keyboard([](auto) { return std::make_unique<vt::KeyboardInput>(); });
        SDL_Event event{};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_M;
        keyboard.onEvent(event);
        check(keyboard.poll(0.016f).pressed(vt::Action::Map), "short key tap reaches action");
        check(!keyboard.poll(0.016f).pressed(vt::Action::Map), "action is consumed once");
        event.key.repeat = true;
        keyboard.onEvent(event);
        check(!keyboard.poll(0.016f).pressed(vt::Action::Map), "autorepeat is not a new press");
        event.key.repeat = false;
        keyboard.onEvent(event);
        check(!keyboard.poll(0.016f, {true, false, true}).pressed(vt::Action::Map),
              "UI capture suppresses keyboard commands");
        keyboard.trigger(vt::Action::Settings);
        check(keyboard.poll(0.016f, {true, false, true}).pressed(vt::Action::Settings),
              "screen command does not depend on physical keyboard capture");
        keyboard.addZoom(0.2f);
        check(std::abs(keyboard.poll(0.016f).zoomDelta - 0.2f) < 1e-5f, "screen zoom enters frame");
        check(keyboard.poll(0.016f).zoomDelta == 0, "screen zoom is consumed once");

        vt::InputSystem mouse([](auto) { return std::make_unique<vt::MouseInput>(); });
        event = {};
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.state = SDL_BUTTON_RMASK;
        event.motion.xrel = 500;
        mouse.onEvent(event);
        check(mouse.poll(0.016f).tiltX == 1, "mouse tilt clamps to contract range");
        check(mouse.poll(0.016f).tiltX == 1, "mouse tilt persists after release");
        check(!mouse.poll(0.016f, {false, false, false}).available, "focus loss disables gameplay input");
        mouse.trigger(vt::Action::Calibrate);
        auto frame = mouse.poll(0.016f);
        check(frame.pressed(vt::Action::Calibrate) && frame.tiltX == 0,
              "calibration resets active mouse tilt");
        event = {};
        event.type = SDL_EVENT_KEY_DOWN;
        event.key.scancode = SDL_SCANCODE_M;
        mouse.onEvent(event);
        check(!mouse.poll(0.016f).pressed(vt::Action::Map), "inactive keyboard strategy is not used");
    }
    SDL_Quit();
    std::printf("Input contract checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

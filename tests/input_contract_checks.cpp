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
        using vt::detail::stepKeyboardTilt;
        const float briefTilt = stepKeyboardTilt(0, 1, 0.05f);
        check(briefTilt > 0 && briefTilt < 0.2f, "brief keyboard press produces a small tilt");
        check(stepKeyboardTilt(briefTilt, 1, 0.05f) > briefTilt, "holding the key increases tilt");
        check(stepKeyboardTilt(briefTilt, 1, 0.5f) == 1, "keyboard tilt saturates at the target");
        const float releasing = stepKeyboardTilt(1, 0, 0.1f);
        check(releasing > 0 && releasing < 1, "release levels the board gradually");
        check(stepKeyboardTilt(releasing, 0, 0.3f) == 0, "releasing settles exactly at neutral");
        const float reversed = stepKeyboardTilt(1, -1, 0.25f);
        check(reversed > 0 && reversed < 1 && stepKeyboardTilt(reversed, -1, 1) == -1,
              "reversing direction passes through neutral instead of snapping");
        check(std::abs(stepKeyboardTilt(1, -1, 0.1f) - stepKeyboardTilt(1, 0, 0.1f)) < 1e-6f,
              "braking with the opposite key is as fast as releasing");
        float smallSteps = 0;
        for (int i = 0; i < 24; ++i)
            smallSteps = stepKeyboardTilt(smallSteps, -1, 1.0f / 120.0f);
        check(std::abs(smallSteps - stepKeyboardTilt(0, -1, 0.2f)) < 1e-5f,
              "keyboard ramp is consistent across frame rates");
    }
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

        event.key.scancode = SDL_SCANCODE_SPACE;
        keyboard.onEvent(event);
        const auto hop = keyboard.poll(0.016f);
        check(hop.pressed(vt::Action::Hop) && !hop.pressed(vt::Action::Calibrate),
              "Space hops without leveling the board");
        event.key.repeat = true;
        keyboard.onEvent(event);
        check(!keyboard.poll(0.016f).pressed(vt::Action::Hop), "holding Space cannot repeat a hop");
        event.key.repeat = false;
        keyboard.onEvent(event);
        check(!keyboard.poll(0.016f, {true, false, true}).pressed(vt::Action::Hop) &&
                  !keyboard.poll(0.016f).pressed(vt::Action::Hop),
              "captured Space never reaches play");
        keyboard.onEvent(event);
        event.key.scancode = SDL_SCANCODE_C;
        keyboard.onEvent(event);
        const auto neutral = keyboard.poll(0.016f);
        check(neutral.pressed(vt::Action::Calibrate) && !neutral.pressed(vt::Action::Hop),
              "C takes priority over a simultaneous hop");
        keyboard.trigger(vt::Action::Hop);
        check(keyboard.poll(0.016f, {true, true, true}).pressed(vt::Action::Hop) &&
                  !keyboard.poll(0.016f).pressed(vt::Action::Hop),
              "the HUD can issue one hop with UI capture");
        keyboard.trigger(vt::Action::Hop);
        check(!keyboard.poll(0.016f, {false, false, false}).pressed(vt::Action::Hop) &&
                  !keyboard.poll(0.016f).pressed(vt::Action::Hop),
              "lost focus discards a hop");

        event.key.scancode = SDL_SCANCODE_Q;
        keyboard.onEvent(event);
        keyboard.trigger(vt::Action::Settings);
        keyboard.addZoom(0.2f);
        keyboard.discardPending();
        const auto loaded = keyboard.poll(0.016f);
        check(!loaded.pressed(vt::Action::Quit) && !loaded.pressed(vt::Action::Settings) &&
                  loaded.zoomDelta == 0,
              "input queued during loading is dropped");
        keyboard.onEvent(event);
        check(keyboard.poll(0.016f).pressed(vt::Action::Quit), "a press after loading works");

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
        event.type = SDL_EVENT_MOUSE_MOTION;
        event.motion.state = SDL_BUTTON_RMASK;
        event.motion.xrel = 100;
        mouse.onEvent(event);
        event = {};
        event.type = SDL_EVENT_MOUSE_WHEEL;
        event.wheel.y = 1;
        mouse.onEvent(event);
        event = {};
        event.type = SDL_EVENT_MOUSE_BUTTON_DOWN;
        event.button.button = SDL_BUTTON_LEFT;
        mouse.onEvent(event);
        mouse.discardPending();
        frame = mouse.poll(0.016f);
        check(frame.tiltX == 0 && frame.zoomDelta == 0 && !frame.pressed(vt::Action::Hop),
              "mouse input queued during loading is dropped");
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

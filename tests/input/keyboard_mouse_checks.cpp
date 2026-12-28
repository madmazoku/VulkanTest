#include "input/strategies/keyboard_input.h"
#include "input/strategies/mouse_input.h"
#include "input_checks.h"
#include <SDL3/SDL.h>
#include <cmath>
#include <memory>

namespace vt::checks
{
void keyboardTiltChecks()
{
    using detail::stepKeyboardTilt;
    const float briefTilt = stepKeyboardTilt(0, 1, 0.05f);
    expect(briefTilt > 0 && briefTilt < 0.2f, "brief keyboard press produces a small tilt");
    expect(stepKeyboardTilt(briefTilt, 1, 0.05f) > briefTilt, "holding the key increases tilt");
    expectEqual(stepKeyboardTilt(briefTilt, 1, 0.5f), 1, "keyboard tilt saturates at the target");
    const float releasing = stepKeyboardTilt(1, 0, 0.1f);
    expect(releasing > 0 && releasing < 1, "release levels the board gradually");
    expectEqual(stepKeyboardTilt(releasing, 0, 0.3f), 0, "releasing settles exactly at neutral");
    const float reversed = stepKeyboardTilt(1, -1, 0.25f);
    expect(reversed > 0 && reversed < 1 && stepKeyboardTilt(reversed, -1, 1) == -1,
           "reversing direction passes through neutral instead of snapping");
    expectNear({{stepKeyboardTilt(1, -1, 0.1f), stepKeyboardTilt(1, 0, 0.1f), 1e-6}},
               "braking with the opposite key is as fast as releasing");
    float smallSteps = 0;
    for (int i = 0; i < 24; ++i)
        smallSteps = stepKeyboardTilt(smallSteps, -1, 1.0f / 120.0f);
    expectNear({{smallSteps, stepKeyboardTilt(0, -1, 0.2f), 1e-5}},
               "keyboard ramp is consistent across frame rates");
}

void keyboardChecks()
{
    InputSystem keyboard([](auto) { return std::make_unique<KeyboardInput>(); });
    SDL_Event event{};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_Q;
    keyboard.onEvent(event);
    expect(keyboard.poll(0.016f).pressed(Action::Quit), "short key tap reaches action");
    expect(!keyboard.poll(0.016f).pressed(Action::Quit), "action is consumed once");
    event.key.repeat = true;
    keyboard.onEvent(event);
    expect(!keyboard.poll(0.016f).pressed(Action::Quit), "autorepeat is not a new press");
    event.key.repeat = false;
    keyboard.onEvent(event);
    expect(!keyboard.poll(0.016f, {true, false, true}).pressed(Action::Quit),
           "UI capture suppresses keyboard commands");
    keyboard.trigger(Action::Settings);
    expect(keyboard.poll(0.016f, {true, false, true}).pressed(Action::Settings),
           "screen command does not depend on physical keyboard capture");
    keyboard.addZoom(0.2f);
    expectNear({{keyboard.poll(0.016f).zoomDelta, 0.2f, 1e-5}}, "screen zoom enters frame");
    expectEqual(keyboard.poll(0.016f).zoomDelta, 0, "screen zoom is consumed once");

    event.key.scancode = SDL_SCANCODE_SPACE;
    keyboard.onEvent(event);
    const auto hop = keyboard.poll(0.016f);
    expect(hop.pressed(Action::Hop) && !hop.pressed(Action::Calibrate),
           "Space hops without leveling the board");
    event.key.repeat = true;
    keyboard.onEvent(event);
    expect(!keyboard.poll(0.016f).pressed(Action::Hop), "holding Space cannot repeat a hop");
    event.key.repeat = false;
    keyboard.onEvent(event);
    expect(!keyboard.poll(0.016f, {true, false, true}).pressed(Action::Hop) &&
               !keyboard.poll(0.016f).pressed(Action::Hop),
           "captured Space never reaches play");
    keyboard.onEvent(event);
    event.key.scancode = SDL_SCANCODE_C;
    keyboard.onEvent(event);
    const auto neutral = keyboard.poll(0.016f);
    expect(neutral.pressed(Action::Calibrate) && !neutral.pressed(Action::Hop),
           "C takes priority over a simultaneous hop");
    keyboard.trigger(Action::Hop);
    expect(keyboard.poll(0.016f, {true, true, true}).pressed(Action::Hop) &&
               !keyboard.poll(0.016f).pressed(Action::Hop),
           "the HUD can issue one hop with UI capture");
    keyboard.trigger(Action::Hop);
    expect(!keyboard.poll(0.016f, {false, false, false}).pressed(Action::Hop) &&
               !keyboard.poll(0.016f).pressed(Action::Hop),
           "lost focus discards a hop");

    event.key.scancode = SDL_SCANCODE_Q;
    keyboard.onEvent(event);
    keyboard.trigger(Action::Settings);
    keyboard.addZoom(0.2f);
    keyboard.discardPending();
    const auto loaded = keyboard.poll(0.016f);
    expect(!loaded.pressed(Action::Quit) && !loaded.pressed(Action::Settings) && loaded.zoomDelta == 0,
           "input queued during loading is dropped");
    keyboard.onEvent(event);
    expect(keyboard.poll(0.016f).pressed(Action::Quit), "a press after loading works");
}

void mouseChecks()
{
    SDL_Event event{};
    InputSystem mouse([](auto) { return std::make_unique<MouseInput>(); });
    event.type = SDL_EVENT_MOUSE_MOTION;
    event.motion.state = SDL_BUTTON_RMASK;
    event.motion.xrel = 500;
    mouse.onEvent(event);
    expectEqual(mouse.poll(0.016f).tilt.x, 1, "mouse tilt clamps to contract range");
    expectEqual(mouse.poll(0.016f).tilt.x, 1, "mouse tilt persists after release");
    expect(!mouse.poll(0.016f, {false, false, false}).available, "focus loss disables gameplay input");
    mouse.trigger(Action::Calibrate);
    auto frame = mouse.poll(0.016f);
    expect(frame.pressed(Action::Calibrate) && frame.tilt.x == 0, "calibration resets active mouse tilt");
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
    expect(frame.tilt.x == 0 && frame.zoomDelta == 0 && !frame.pressed(Action::Hop),
           "mouse input queued during loading is dropped");
    event = {};
    event.type = SDL_EVENT_KEY_DOWN;
    event.key.scancode = SDL_SCANCODE_Q;
    mouse.onEvent(event);
    expect(!mouse.poll(0.016f).pressed(Action::Quit), "inactive keyboard strategy is not used");
}
} // namespace vt::checks

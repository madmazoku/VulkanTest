#include "input.h"
#include "input/motion_state.h"
#include "input/strategies/gamepad_motion_input.h"
#include "input/strategies/gamepad_stick_input.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

namespace
{

struct Probe
{
    vt::InputFrame frame;
    bool attached = true;
    int frames = 0;
    int events = 0;
    int calibrations = 0;
    int destroyed = 0;
};

class ProbeInput final : public vt::IInputStrategy
{
  public:
    explicit ProbeInput(std::shared_ptr<Probe> state) : state_(std::move(state)) {}
    ~ProbeInput() override
    {
        ++state_->destroyed;
    }
    vt::InputSource source() const override
    {
        return state_->frame.source;
    }
    bool connected() const override
    {
        return state_->attached;
    }
    void onEvent(const SDL_Event&) override
    {
        ++state_->events;
    }
    vt::InputFrame getFrame(const vt::InputUpdate&) override
    {
        ++state_->frames;
        return state_->frame;
    }
    void calibrate() override
    {
        ++state_->calibrations;
    }

  private:
    std::shared_ptr<Probe> state_;
};

bool SDLCALL enableSensors(void*, bool)
{
    return true;
}

SDL_JoystickID attachPad(bool motion)
{
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    description.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    description.name = motion ? "VulkanTest virtual IMU" : "VulkanTest virtual stick";
    SDL_VirtualJoystickSensorDesc sensors[] = {{SDL_SENSOR_ACCEL, 60}, {SDL_SENSOR_GYRO, 60}};
    if (motion)
    {
        description.nsensors = 2;
        description.sensors = sensors;
        description.SetSensorsEnabled = enableSensors;
    }
    return SDL_AttachVirtualJoystick(&description);
}

} // namespace

int checkInputStrategies()
{
    using namespace vt;
    int failures = 0;
    auto check = [&](bool success, const char* name)
    {
        if (!success)
        {
            std::fprintf(stderr, "FAIL: %s (%s)\n", name, SDL_GetError());
            ++failures;
        }
    };

    // Exactly one strategy is constructed, receives events and supplies frames.
    auto first = std::make_shared<Probe>();
    auto second = std::make_shared<Probe>();
    first->frame.source = InputSource::GamepadMotion;
    first->frame.available = true;
    first->frame.tiltX = 0.5f;
    second->frame.source = InputSource::Mouse;
    second->frame.available = true;
    int selections = 0;
    {
        InputSystem input([&](auto)
                          { return std::make_unique<ProbeInput>(selections++ == 0 ? first : second); });
        SDL_Event event{};
        input.onEvent(event);
        for (int i = 0; i < 30; ++i)
        {
            input.poll(0.016f);
        }
        check(selections == 1 && first->frames == 30 && second->frames == 0,
              "startup selects one strategy; alternatives are not polled");
        input.poll(0.016f, {false, false, false});
        check(selections == 1, "focus loss does not trigger device selection");
        first->frame.available = false;
        check(!input.poll(0.016f).available && selections == 1,
              "stale sensor samples do not mean controller disconnection");
        first->frame.available = true;
        input.trigger(Action::Calibrate);
        auto frame = input.poll(0.016f);
        check(first->calibrations == 1 && second->calibrations == 0 && frame.tiltX == 0,
              "only active strategy is calibrated");
        const int oldFrames = first->frames;
        first->attached = false;
        frame = input.poll(0.016f);
        check(selections == 2 && first->destroyed == 1 && frame.source == InputSource::Mouse,
              "disconnect destroys old strategy and selects replacement");
        input.onEvent(event);
        input.poll(0.016f);
        check(first->frames == oldFrames && first->events == 1 && second->events == 1,
              "old strategy receives no further frames or events");
        check(selections == 2, "healthy replacement is not reselected every frame");
    }
    check(second->destroyed == 1, "active strategy is released with the input system");

    // Manual selection replaces only the active strategy; failure preserves it.
    {
        auto state = std::make_shared<Probe>();
        state->frame.source = InputSource::Keyboard;
        state->frame.available = true;
        int calls = 0;
        InputSystem input(
            [&](std::optional<InputSource> requested) -> std::unique_ptr<IInputStrategy>
            {
                ++calls;
                if (requested == InputSource::PhoneMotion)
                    return nullptr;
                return std::make_unique<ProbeInput>(state);
            });
        input.trigger(Action::Map);
        input.addZoom(1);
        check(input.selectSource(InputSource::Keyboard), "manual selection succeeds");
        auto frame = input.poll(0.016f);
        check(input.requestedSource() == InputSource::Keyboard && !frame.pressed(Action::Map) &&
                  frame.zoomDelta == 0,
              "selection clears pending UI commands");
        check(!input.selectSource(InputSource::PhoneMotion) &&
                  input.requestedSource() == InputSource::Keyboard,
              "unavailable choice preserves the current selection");
        const int previousCalls = calls;
        input.poll(0.016f);
        check(calls == previousCalls, "manual choice is not recreated every frame");
        state->attached = false;
        input.poll(0.016f);
        check(!input.requestedSource(), "device loss returns to Auto");
        check(input.selectSource(std::nullopt) && !input.requestedSource(),
              "Auto can be selected explicitly");
    }

    // Exercise actual SDL gamepad strategies using temporary virtual controllers.
    const SDL_JoystickID stickId = attachPad(false);
    const SDL_JoystickID motionId = attachPad(true);
    check(stickId != 0 && motionId != 0, "virtual controllers attach");
    const auto sources = availableSdlInputSources();
    check(std::find(sources.begin(), sources.end(), InputSource::Stick) != sources.end() &&
              std::find(sources.begin(), sources.end(), InputSource::GamepadMotion) != sources.end(),
          "source menu exposes connected stick and motion capabilities");
    const InputUpdate update{0.016f, 25, {}};
    if (stickId)
    {
        SDL_Gamepad* pad = SDL_OpenGamepad(stickId);
        check(pad != nullptr, "ordinary virtual pad opens");
        if (pad)
        {
            GamepadStickInput stick(pad);
            SDL_Joystick* joystick = SDL_GetGamepadJoystick(pad);
            SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767);
            SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -32768);
            SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
            SDL_UpdateJoysticks();
            auto frame = stick.getFrame(update);
            check(frame.available && frame.tiltX > 0.99f && frame.tiltY == 1,
                  "ordinary pad provides tilt without sensors");
            check(frame.pressed(Action::Calibrate), "ordinary pad supplies command bindings");
        }
    }
    if (motionId)
    {
        SDL_Gamepad* pad = SDL_OpenGamepad(motionId);
        check(pad != nullptr, "motion virtual pad opens");
        if (pad)
        {
            GamepadMotionInput motion(pad);
            SDL_Joystick* joystick = SDL_GetGamepadJoystick(pad);
            const float gravity[] = {0, 0, 9.80665f};
            const float gyro[] = {0, 0, 0};
            SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_ACCEL, SDL_GetTicksNS(), gravity, 3);
            SDL_SendJoystickVirtualSensorData(joystick, SDL_SENSOR_GYRO, SDL_GetTicksNS(), gyro, 3);
            SDL_UpdateJoysticks();
            SDL_Event event;
            while (SDL_PollEvent(&event))
            {
                motion.onEvent(event);
            }
            check(motion.getFrame(update).available && motion.diagnostics()->accelSamples > 0,
                  "motion pad receives real SDL sensor events");
        }
        auto stickChoice = makeSdlInputStrategy(InputSource::Stick);
        check(stickChoice && stickChoice->source() == InputSource::Stick,
              "manual stick choice overrides motion priority");
        auto selected = makeSdlInputStrategy();
        check(selected->source() == InputSource::GamepadMotion,
              "startup prefers a motion pad when ordinary and motion pads exist");
    }
    if (stickId)
    {
        SDL_DetachVirtualJoystick(stickId);
    }
    if (motionId)
    {
        SDL_DetachVirtualJoystick(motionId);
    }

    MotionState sensor;
    sensor.acceleration({0, 0, 9.80665f}, 1'000'000'000);
    sensor.update(0.016f, 1'010'000'000);
    check(sensor.diagnostics().ready, "fresh acceleration initializes orientation");
    sensor.update(0.016f, 1'600'000'000);
    check(!sensor.diagnostics().ready, "stale IMU data is rejected");
    std::printf("Strategy checks: %s\n", failures ? "FAILED" : "passed");
    return failures;
}

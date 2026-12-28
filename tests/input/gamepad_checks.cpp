#include "input/strategies/gamepad_motion_input.h"
#include "input/strategies/gamepad_stick_input.h"
#include "virtual_pad.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <glm/geometric.hpp>
#include <memory>
#include <optional>
#include <stdexcept>
#include <type_traits>

namespace vt::checks
{
namespace
{
constexpr InputUpdate update{0.016f, 25, {}};

void checkShove(SDL_JoystickID id, SDL_SensorType accel)
{
    auto pad = makeSdlInputStrategy(InputSelection{InputSource::GamepadMotion, id});
    check(pad != nullptr, "a controller with an accelerometer offers motion input");
    if (!pad)
        return;
    check(pad->activate(), "motion sensors enable");
    SDL_Joystick* joystick = SDL_GetJoystickFromID(id);
    auto sendSample = [&](float yAcceleration)
    {
        const bool moving = yAcceleration != 0;
        const float reading[] = {moving ? 2.f : 0.f, SDL_STANDARD_GRAVITY + yAcceleration,
                                 moving ? 4.f : 0.f};
        check(SDL_SendJoystickVirtualSensorData(joystick, accel, SDL_GetTicksNS(), reading, 3),
              "virtual controller delivers acceleration");
        SDL_UpdateJoysticks();
        SDL_Event event;
        while (SDL_PollEvent(&event))
            pad->onEvent(event);
        return pad->getFrame(update);
    };
    const auto still = sendSample(0);
    check(still.available && still.boardAcceleration == Vec3(0) && pad->diagnostics()->accelSamples > 0,
          "gravity alone produces no board translation");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, true);
    check(sendSample(0).pressed(Action::Hop) && !sendSample(0).pressed(Action::Hop),
          "West also hops exactly once with controller motion enabled");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, false);
    const auto moving = sendSample(-13.f);
    check(moving.available && glm::distance(moving.boardAcceleration, Vec3(2, -4, -13)) < .001f,
          "a shove from a Y-up controller reaches physics in the calibrated board axes");
}
} // namespace

void gamepadSourceChecks()
{
    VirtualPad stick;
    VirtualPad motion{motionSensors};
    check(stick.id && motion.id, "virtual controllers attach");
    const auto sources = availableSdlInputSources();
    const auto offers = [&](InputSelection selection)
    {
        return std::any_of(sources.begin(), sources.end(),
                           [&](const auto& option) { return option.selection == selection; });
    };
    check(offers({InputSource::Stick, stick.id}) && offers({InputSource::GamepadMotion, motion.id}) &&
              offers({InputSource::Stick, motion.id}) && !offers({InputSource::GamepadMotion, stick.id}),
          "source menu lists each real device and its capabilities");
    auto explicitPad = makeSdlInputStrategy(InputSelection{InputSource::Stick, motion.id});
    check(explicitPad && explicitPad->getFrame({}).deviceId == motion.id &&
              !makeSdlInputStrategy(InputSelection{InputSource::GamepadMotion, stick.id}),
          "a manual device choice opens the selected pad only");
    explicitPad.reset();
    const auto stickChoice = makeSdlInputStrategy(InputSource::Stick);
    check(stickChoice && stickChoice->source() == InputSource::Stick,
          "manual stick choice overrides motion priority");
    InputSystem automatic;
    const auto selected = automatic.poll(.016f).source;
#ifdef __ANDROID__
    if (offers(InputSource::DeviceMotion))
        check(selected == InputSource::DeviceMotion,
              "Android prefers the built-in accelerometer to an attached motion pad");
    else
#endif
        check(selected == InputSource::GamepadMotion,
              "startup prefers a motion pad when ordinary and motion pads exist");
}

void gamepadStickChecks()
{
    VirtualPad virtualPad;
    SDL_Gamepad* pad = SDL_OpenGamepad(virtualPad.id);
    check(pad != nullptr, "ordinary virtual pad opens");
    if (!pad)
        return;
    GamepadStickInput stick{GamepadHandle(pad)};
    SDL_Joystick* joystick = SDL_GetGamepadJoystick(pad);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTX, 32767);
    SDL_SetJoystickVirtualAxis(joystick, SDL_GAMEPAD_AXIS_LEFTY, -32768);
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_SOUTH, true);
    SDL_UpdateJoysticks();
    SDL_Event event;
    while (SDL_PollEvent(&event))
        stick.onEvent(event);
    auto frame = stick.getFrame(update);
    check(frame.available && frame.tilt.x > 0.99f && frame.tilt.y == 1 && frame.boardAcceleration == Vec3(0),
          "ordinary pad provides tilt without sensors");
    check(frame.pressed(Action::Calibrate), "ordinary pad supplies command bindings");
    stick.getFrame({0.016f, 25, {false, false, false}});
    check(!stick.getFrame(update).pressed(Action::Calibrate),
          "a button held while focus returns is not a new press");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, true);
    SDL_UpdateJoysticks();
    check(stick.getFrame(update).zoomDelta > 0, "R1 zooms in");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_RIGHT_SHOULDER, false);
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_LEFT_SHOULDER, true);
    SDL_UpdateJoysticks();
    check(stick.getFrame(update).zoomDelta < 0, "L1 zooms out");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, true);
    SDL_UpdateJoysticks();
    while (SDL_PollEvent(&event))
        stick.onEvent(event);
    check(stick.getFrame(update).pressed(Action::Hop) && !stick.getFrame(update).pressed(Action::Hop),
          "West on a stick pad hops once even when held");
    stick.getFrame({0.016f, 25, {false, false, false}});
    check(!stick.getFrame(update).pressed(Action::Hop), "restoring focus with West held cannot hop");
    SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_WEST, false);
    const auto setStart = [&](bool down)
    {
        SDL_SetJoystickVirtualButton(joystick, SDL_GAMEPAD_BUTTON_START, down);
        SDL_UpdateJoysticks();
        while (SDL_PollEvent(&event))
            stick.onEvent(event);
    };
    setStart(true);
    stick.discardPending();
    check(!stick.getFrame(update).pressed(Action::Settings),
          "a button held through loading is not a new press");
    setStart(false);
    stick.getFrame(update);
    setStart(true);
    check(stick.getFrame(update).pressed(Action::Settings), "pressing it again after loading works");
    setStart(false);
}

void gamepadShoveChecks()
{
    {
        VirtualPad motion{motionSensors};
        checkShove(motion.id, SDL_SENSOR_ACCEL);
    }
    for (auto type : {SDL_SENSOR_ACCEL_L, SDL_SENSOR_ACCEL_R})
    {
        const SDL_VirtualJoystickSensorDesc halfSensor[] = {{type, 60}};
        VirtualPad pad{halfSensor};
        check(pad.id != 0, "accelerometer-only virtual pad attaches");
        if (pad.id)
            checkShove(pad.id, type);
    }
}

void gamepadSensorChecks()
{
    {
        VirtualPad rejected{motionSensors}, working{motionSensors};
        rejected.probe.rejectEnable = true;
        InputSystem automatic(makeSdlInputStrategy,
                              [&]
                              {
                                  return std::vector<InputOption>{
                                      {{InputSource::GamepadMotion, rejected.id}, "Rejected"},
                                      {{InputSource::GamepadMotion, working.id}, "Working"},
                                      {{InputSource::Stick, rejected.id}, "Stick"}};
                              });
        const auto selected = automatic.poll(.016f);
        check(selected.source == InputSource::GamepadMotion && selected.deviceId == working.id,
              "Auto tries the next motion controller before falling back to a stick");
        automatic.setMaxAngleDegrees(120);
        check(automatic.maxAngleDegrees() == maxTiltDegrees, "tilt setting clamps above the maximum");
        automatic.setMaxAngleDegrees(0);
        check(automatic.maxAngleDegrees() == minTiltDegrees, "tilt setting clamps below the minimum");
    }
    VirtualPad motion{motionSensors};
    SDL_Gamepad* pad = SDL_OpenGamepad(motion.id);
    {
        InputSystem input(
            [&](InputSelection source) -> std::unique_ptr<IInputStrategy>
            {
                if (source.source == InputSource::DeviceMotion)
                    return nullptr;
                if (source.source == InputSource::Stick)
                    return std::make_unique<GamepadStickInput>(openGamepad(motion.id));
                return std::make_unique<GamepadMotionInput>(openGamepad(motion.id));
            });
        check(motion.probe.enabled && SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL), "motion enables IMU");
        check(input.selectSource(InputSource::Stick) == SourceSelectionResult::Selected &&
                  !motion.probe.enabled && !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL) &&
                  !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO),
              "motion to stick disables both sensors while the handle stays open");
        check(input.selectSource(InputSource::GamepadMotion) == SourceSelectionResult::Selected &&
                  motion.probe.enabled,
              "stick to motion enables IMU");
        check(input.selectSource(InputSource::GamepadMotion) == SourceSelectionResult::Selected &&
                  motion.probe.enabled && SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL) &&
                  SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO),
              "motion to motion leaves the replacement sensors enabled");
        const int changes = motion.probe.changes;
        check(input.selectSource(InputSource::DeviceMotion) == SourceSelectionResult::Retained &&
                  motion.probe.enabled && motion.probe.changes == changes,
              "failed replacement leaves the current sensors untouched");
        check(input.selectSource(std::nullopt) == SourceSelectionResult::Selected && motion.probe.enabled,
              "motion to Auto keeps sensors enabled");
        check(input.selectSource(InputSource::Stick) == SourceSelectionResult::Selected,
              "stick is available before a failed IMU activation");
        motion.probe.rejectEnable = true;
        check(input.selectSource(InputSource::GamepadMotion) == SourceSelectionResult::Retained &&
                  input.requestedSource() == InputSource::Stick && input.poll(.016f).available &&
                  input.poll(.016f).source == InputSource::Stick,
              "failed motion activation keeps the working stick strategy");
        check(input.selectSource(std::nullopt) == SourceSelectionResult::Selected &&
                  !input.requestedSource() && input.poll(.016f).available &&
                  input.poll(.016f).source == InputSource::Stick,
              "Auto falls back to stick when the advertised IMU cannot be enabled");
        motion.probe.rejectEnable = false;
        check(input.selectSource(InputSource::GamepadMotion) == SourceSelectionResult::Selected &&
                  motion.probe.enabled,
              "motion can be selected again after the device recovers");
    }
    check(!motion.probe.enabled,
          "destroying the active strategy disables IMU even with another open reference");
    SDL_CloseGamepad(pad);
}

void gamepadHandleChecks()
{
    static_assert(!std::is_copy_constructible_v<GamepadMotionInput>);
    static_assert(!std::is_move_constructible_v<GamepadStickInput>);
    bool nullRejected = false;
    try
    {
        GamepadStickInput invalid(nullptr);
    }
    catch (const std::invalid_argument&)
    {
        nullRejected = true;
    }
    check(nullRejected, "null controller handles are rejected");
}
} // namespace vt::checks

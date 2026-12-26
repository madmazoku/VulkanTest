#include "ball_contacts.h"
#include "ball_haptics.h"
#include "board_simulation.h"
#include "input.h"
#include "input/motion_state.h"
#include "input/strategies/device_motion_input.h"
#include "input/strategies/gamepad_motion_input.h"
#include "input/strategies/gamepad_stick_input.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>
#include <numbers>
#include <span>
#include <stdexcept>
#include <type_traits>
#include <utility>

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

struct SensorProbe
{
    bool enabled = false;
    int changes = 0;
    int pulses = 0;
    Uint16 high = 0;
    Uint16 low = 0;
};
bool SDLCALL recordRumble(void* userdata, Uint16 low, Uint16 high)
{
    auto& probe = *static_cast<SensorProbe*>(userdata);
    ++probe.pulses;
    probe.high = high;
    probe.low = low;
    return true;
}
bool SDLCALL enableSensors(void* userdata, bool enabled)
{
    if (auto* probe = static_cast<SensorProbe*>(userdata))
    {
        probe->enabled = enabled;
        ++probe->changes;
    }
    return true;
}

SDL_JoystickID attachPad(std::span<const SDL_VirtualJoystickSensorDesc> sensors, SensorProbe* probe)
{
    SDL_VirtualJoystickDesc description;
    SDL_INIT_INTERFACE(&description);
    description.userdata = probe;
    description.Rumble = recordRumble;
    description.type = SDL_JOYSTICK_TYPE_GAMEPAD;
    description.naxes = SDL_GAMEPAD_AXIS_COUNT;
    description.nbuttons = SDL_GAMEPAD_BUTTON_COUNT;
    description.axis_mask = (1u << SDL_GAMEPAD_AXIS_COUNT) - 1;
    description.button_mask = (1u << SDL_GAMEPAD_BUTTON_COUNT) - 1;
    description.name = sensors.empty() ? "VulkanTest virtual stick" : "VulkanTest virtual IMU";
    if (!sensors.empty())
    {
        description.nsensors = static_cast<Uint16>(sensors.size());
        description.sensors = sensors.data();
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
    first->frame.boardAcceleration = {0, 0, -12};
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
        check(input.poll(0.016f, {false, false, false}).boardAcceleration == Vec3(0),
              "background input cannot apply a stale shove");
        check(selections == 1, "focus loss does not trigger device selection");
        first->frame.available = false;
        check(!input.poll(0.016f).available && selections == 1,
              "stale sensor samples do not mean controller disconnection");
        first->frame.available = true;
        input.trigger(Action::Calibrate);
        auto frame = input.poll(0.016f);
        check(first->calibrations == 1 && second->calibrations == 0 && frame.tiltX == 0 &&
                  frame.boardAcceleration == Vec3(0),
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
            [&](std::optional<InputSelection> requested) -> std::unique_ptr<IInputStrategy>
            {
                ++calls;
                if (requested == InputSource::DeviceMotion)
                    return nullptr;
                return std::make_unique<ProbeInput>(state);
            });
        input.trigger(Action::Map);
        input.trigger(Action::Hop);
        input.addZoom(1);
        check(input.selectSource(InputSource::Keyboard), "manual selection succeeds");
        auto frame = input.poll(0.016f);
        check(input.requestedSource() == InputSource::Keyboard && !frame.pressed(Action::Map) &&
                  !frame.pressed(Action::Hop) && frame.zoomDelta == 0,
              "selection clears pending UI commands");
        check(!input.selectSource(InputSource::DeviceMotion) &&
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
    SensorProbe stickProbe;
    const SDL_JoystickID stickId = attachPad({}, &stickProbe);
    SensorProbe sensorProbe;
    const SDL_VirtualJoystickSensorDesc sensors[] = {{SDL_SENSOR_ACCEL, 60}, {SDL_SENSOR_GYRO, 60}};
    const SDL_JoystickID motionId = attachPad(sensors, &sensorProbe);
    check(stickId != 0 && motionId != 0, "virtual controllers attach");
    const auto sources = availableSdlInputSources();
    const auto offers = [&](InputSelection selection)
    {
        return std::any_of(sources.begin(), sources.end(),
                           [&](const auto& option) { return option.selection == selection; });
    };
    check(offers({InputSource::Stick, stickId}) && offers({InputSource::GamepadMotion, motionId}) &&
              offers({InputSource::Stick, motionId}) && !offers({InputSource::GamepadMotion, stickId}),
          "source menu lists each real device and its capabilities");
    auto explicitPad = makeSdlInputStrategy(InputSelection{InputSource::Stick, motionId});
    check(explicitPad && explicitPad->getFrame({}).deviceId == motionId &&
              !makeSdlInputStrategy(InputSelection{InputSource::GamepadMotion, stickId}),
          "a manual device choice opens the selected pad only");
    explicitPad.reset();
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
            SDL_Event event;
            while (SDL_PollEvent(&event))
                stick.onEvent(event);
            auto frame = stick.getFrame(update);
            check(frame.available && frame.tiltX > 0.99f && frame.tiltY == 1 &&
                      frame.boardAcceleration == Vec3(0),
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
    }
    auto checkShove = [&](SDL_JoystickID id, SDL_SensorType accel)
    {
        auto pad = makeSdlInputStrategy(InputSelection{InputSource::GamepadMotion, id});
        check(pad != nullptr, "a controller with an accelerometer offers motion input");
        if (!pad)
            return;
        pad->activate();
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
    };
    if (motionId)
    {
        checkShove(motionId, SDL_SENSOR_ACCEL);
        auto stickChoice = makeSdlInputStrategy(InputSource::Stick);
        check(stickChoice && stickChoice->source() == InputSource::Stick,
              "manual stick choice overrides motion priority");
        auto selected = makeSdlInputStrategy();
#ifdef __ANDROID__
        if (offers(InputSource::DeviceMotion))
            check(selected->source() == InputSource::DeviceMotion,
                  "Android prefers the built-in accelerometer to an attached motion pad");
        else
#endif
            check(selected->source() == InputSource::GamepadMotion,
                  "startup prefers a motion pad when ordinary and motion pads exist");
    }
    if (motionId)
    {
        SDL_Gamepad* pad = SDL_OpenGamepad(motionId);
        {
            InputSystem input(
                [&](std::optional<InputSelection> source) -> std::unique_ptr<IInputStrategy>
                {
                    if (source == InputSource::DeviceMotion)
                        return nullptr;
                    if (source == InputSource::Stick)
                        return std::make_unique<GamepadStickInput>(SDL_OpenGamepad(motionId));
                    return std::make_unique<GamepadMotionInput>(SDL_OpenGamepad(motionId));
                });
            check(sensorProbe.enabled && SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL),
                  "motion enables IMU");
            check(input.selectSource(InputSource::Stick) && !sensorProbe.enabled &&
                      !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL) &&
                      !SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO),
                  "motion to stick disables both sensors while the handle stays open");
            check(input.selectSource(InputSource::GamepadMotion) && sensorProbe.enabled,
                  "stick to motion enables IMU");
            check(input.selectSource(InputSource::GamepadMotion) && sensorProbe.enabled &&
                      SDL_GamepadSensorEnabled(pad, SDL_SENSOR_ACCEL) &&
                      SDL_GamepadSensorEnabled(pad, SDL_SENSOR_GYRO),
                  "motion to motion leaves the replacement sensors enabled");
            const int changes = sensorProbe.changes;
            check(!input.selectSource(InputSource::DeviceMotion) && sensorProbe.enabled &&
                      sensorProbe.changes == changes,
                  "failed replacement leaves the current sensors untouched");
            check(input.selectSource(std::nullopt) && sensorProbe.enabled,
                  "motion to Auto keeps sensors enabled");
        }
        check(!sensorProbe.enabled,
              "destroying the active strategy disables IMU even with another open reference");
        SDL_CloseGamepad(pad);
    }
    for (auto type : {SDL_SENSOR_ACCEL_L, SDL_SENSOR_ACCEL_R})
    {
        SensorProbe halfProbe;
        const SDL_VirtualJoystickSensorDesc halfSensor[] = {{type, 60}};
        const auto id = attachPad(halfSensor, &halfProbe);
        check(id != 0, "accelerometer-only virtual pad attaches");
        if (id)
        {
            checkShove(id, type);
            SDL_DetachVirtualJoystick(id);
        }
    }
    if (motionId && stickId)
    {
        auto* motionPad = SDL_OpenGamepad(motionId);
        auto* stickPad = SDL_OpenGamepad(stickId);
        check(motionPad && stickPad, "both rumble devices open");
        if (motionPad && stickPad)
        {
            InputFrame active;
            active.available = true;
            active.source = InputSource::GamepadMotion;
            active.deviceId = motionId;
            LevelDefinition level;
            WorldFrame world;
            world.floorContact = FloorContact{BoardMaterial::Smooth, 1.f};
            {
                BallHaptics feedback;
                feedback.update(active, world, level, 0, 100);
                const auto smooth = sensorProbe.high;
                check(smooth > 0 && stickProbe.high == 0, "rolling rumble reaches only the active pad");
                const int writes = sensorProbe.pulses;
                active.source = InputSource::Stick;
                world.floorContact->material = BoardMaterial::Grip;
                feedback.update(active, world, level, 0, 101);
                check(sensorProbe.pulses == writes,
                      "a frame or strategy change on the same pad does not restart a pulse");
                feedback.update(active, world, level, 0, 240);
                const auto rough = sensorProbe.high;
                const auto roughLow = sensorProbe.low;
                check(roughLow < rough, "rolling emphasizes the high-frequency motor");
                check(rough > smooth, "rough floor produces stronger rumble at the same speed");
                world.floorContact->tangentialSpeed = 2;
                feedback.update(active, world, level, 0, 380);
                check(sensorProbe.high > rough, "faster rolling produces stronger rumble");
                active.deviceId = stickId;
                feedback.update(active, world, level, 0, 381);
                check(sensorProbe.high == 0 && stickProbe.high > 0,
                      "switching pads silences the old one immediately");
                world.floorContact.reset();
                feedback.update(active, world, level, 0, 382);
                check(stickProbe.high == 0, "loss of floor contact cuts rumble");
                world.floorContact = FloorContact{BoardMaterial::Grip, 1.f};
                feedback.update(active, world, level, 0, 383);
                world.floorContact->tangentialSpeed = 0;
                feedback.update(active, world, level, 0, 384);
                check(stickProbe.high == 0, "a resting ball is silent");
                world.floorContact->tangentialSpeed = 1;
                feedback.update(active, world, level, 0, 385);
                active.available = false;
                feedback.update(active, world, level, 0, 386);
                check(stickProbe.high == 0, "unavailable input stops feedback");
                active.available = true;
                feedback.update(active, world, level, 0, 387);
                feedback.stop();
                check(stickProbe.high == 0, "pausing cuts an active pulse");
                active.source = InputSource::Keyboard;
                feedback.update(active, world, level, 0, 388);
                check(stickProbe.high == 0 && sensorProbe.high == 0, "keyboard leaves both pads silent");
                active.source = InputSource::Stick;
                feedback.update(active, world, level, 0, 389);
                check(stickProbe.high > 0, "rolling restarts after pause");
                feedback.update(active, world, level, .6f, 390);
                const auto lightHit = stickProbe.low;
                check(lightHit > 3 * roughLow && lightHit > stickProbe.high,
                      "an ordinary impact stands out on rough ground and emphasizes the low-frequency motor");
                world.floorContact.reset();
                const int afterHit = stickProbe.pulses;
                feedback.update(active, world, level, 0, 391);
                feedback.update(active, world, level, .5f, 400);
                check(stickProbe.pulses == afterHit, "flight and a weaker contact preserve the impact pulse");
                feedback.update(active, world, level, 1.2f, 405);
                check(std::abs(int(stickProbe.low) - 2 * int(lightHit)) <= 1,
                      "a stronger impact takes priority, proportional to impulse");
                feedback.update(active, world, level, 0, 448);
                check(stickProbe.high > 0, "airborne impact plays its full duration");
                feedback.update(active, world, level, 0, 449);
                check(stickProbe.high == 0, "flight is quiet after the impact ends");
                feedback.update(active, world, level, 8.f, 480);
                check(stickProbe.low == 65535, "very strong impacts saturate safely");
                feedback.stop();
                feedback.update(active, world, level, 0, 481);
                check(stickProbe.high == 0, "pause cuts a hit and resuming does not replay it");
                world.floorContact = FloorContact{BoardMaterial::Grip, 1.f};
                feedback.update(active, world, level, 1.f, 500);
                feedback.update(active, world, level, 0, 541);
                check(stickProbe.low == 0 && stickProbe.high == 0,
                      "a hit ends with a silent gap even on rough ground");
                feedback.update(active, world, level, 0, 585);
                check(stickProbe.low == 0 && stickProbe.high == 0, "rough rolling cannot fill the gap");
                feedback.update(active, world, level, 0, 586);
                check(stickProbe.high == rough, "rolling resumes after the silent gap");
            }
            check(stickProbe.high == 0, "destroying feedback cuts the final pulse");

            // Drive the real wall solver and record the resulting SDL motor commands.
            const BoardMesh mesh(level);
            struct MeasuredHit
            {
                Uint16 low, high;
                Uint64 duration;
            };
            auto measureWallHit = [&](float normalSpeed, float tangentSpeed)
            {
                BallState ball;
                ball.position = {level.halfSize.x - level.ball.radius, 0, level.ball.radius};
                ball.velocity = {normalSpeed, tangentSpeed, 0};
                ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), ball.velocity) / level.ball.radius;
                const auto contacts = advanceBall(mesh, level, ball, {}, BoardSimulation::stepSeconds);
                world.floorContact = contacts.floor;
                BallHaptics feedback;
                feedback.update(active, world, level, contacts.impactImpulse, 0);
                MeasuredHit hit{stickProbe.low, stickProbe.high, 0};
                // Remove rolling feedback from subsequent frames to isolate the hit duration.
                world.floorContact.reset();
                if (contacts.impactImpulse == 0)
                {
                    feedback.update(active, world, level, 0, 1);
                    check(stickProbe.low == 0 && stickProbe.high == 0,
                          "rolling stops immediately upon losing support");
                }
                else
                {
                    for (Uint64 ms = 1; ms <= 200 && stickProbe.low > 0; ++ms)
                    {
                        feedback.update(active, world, level, 0, ms);
                        hit.duration = ms;
                    }
                }
                std::printf("Wall: normal %.1f, tangent %.1f, impulse %.3f Ns, low %.1f%%, high %.1f%%, "
                            "impact %llu ms\n",
                            normalSpeed, tangentSpeed, contacts.impactImpulse, hit.low * 100.f / 65535,
                            hit.high * 100.f / 65535, static_cast<unsigned long long>(hit.duration));
                return hit;
            };
            const auto along = measureWallHit(0, 6);
            const auto graze = measureWallHit(.5f, 6);
            const auto soft = measureWallHit(1, 0);
            const auto medium = measureWallHit(3, 0);
            const auto fast = measureWallHit(6, 0);
            const auto hard = measureWallHit(9, 0);
            check(along.low > 0 && along.low < along.high && along.duration == 0,
                  "travelling along the wall produces rolling texture only");
            check(graze.low > graze.high && graze.low < soft.low && graze.duration < soft.duration,
                  "a fast grazing approach produces only a light tap");
            check(std::abs(3 * int(soft.low) - int(medium.low)) <= 3 &&
                      std::abs(2 * int(medium.low) - int(fast.low)) <= 3 &&
                      std::abs(3 * int(medium.low) - int(hard.low)) <= 3 && hard.low < 65535,
                  "head-on impacts scale with momentum through 1, 3, 6 and 9 units/s without clipping");
            check(soft.duration < medium.duration && medium.duration < fast.duration &&
                      fast.duration < hard.duration,
                  "faster rebounds also have a longer pulse");
        }
        SDL_CloseGamepad(stickPad);
        SDL_CloseGamepad(motionPad);
    }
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
    if (stickId)
    {
        SDL_DetachVirtualJoystick(stickId);
    }
    if (motionId)
    {
        SDL_DetachVirtualJoystick(motionId);
    }

    // Replay a soft 100 ms push and 100 ms brake at 120 Hz, batching raw samples as SDL does.
    auto replayLift = [&](Vec3 neutral, Vec3 direction, float amplitude, int samplesPerFrame)
    {
        MotionState imu;
        BoardSimulation board(LevelDefinition{});
        constexpr float dt = BoardSimulation::stepSeconds;
        std::uint64_t timestamp = 1'000'000'000;
        int releases = 0, airTicks = 0, longestFlight = 0;
        float peak = 0;
        for (int i = 0; i < 240; ++i)
        {
            const float a =
                i >= 24 && i < 48 ? amplitude * std::sin((i - 24) * std::numbers::pi_v<float> / 12.f) : 0.f;
            timestamp += 8'333'333;
            imu.acceleration(SDL_STANDARD_GRAVITY * neutral + a * direction, timestamp);
            if ((i + 1) % samplesPerFrame != 0)
                continue;
            imu.update(samplesPerFrame * dt, timestamp);
            InputFrame input;
            imu.applyMotion(input, 25);
            releases += input.liftSpeed > 0;
            for (int s = 0; s < samplesPerFrame; ++s)
            {
                board.step({input.tiltX, input.tiltY}, 25, input.boardAcceleration,
                           std::exchange(input.liftSpeed, 0.f));
                airTicks = board.frame().floorContact ? 0 : airTicks + 1;
                longestFlight = std::max(longestFlight, airTicks);
                peak = std::max(peak, board.frame().riseAboveSupport / board.level().ball.radius);
            }
            imu.applyMotion(input, 25);
            check(input.liftSpeed == 0, "one sensor stroke is delivered only once");
        }
        check(board.frame().floorContact.has_value(), "the ball lands after the flick");
        if (direction == neutral && amplitude >= 3.5f)
        {
            check(releases == 1 && peak > .55f && longestFlight * dt > .35f,
                  "a modest sub-g hand flick produces a visible ballistic hop");
            std::printf("Flick %.1f m/s^2, %d fps: %.2f radii, %.2f s airborne\n", amplitude,
                        120 / samplesPerFrame, peak, longestFlight * dt);
        }
        else
            check(releases == 0 && peak < .01f, "horizontal motion and stationary sensor noise do not jump");
        return peak;
    };
    for (int batch : {1, 2, 4})
        replayLift({0, 0, 1}, {0, 0, 1}, 3.5f, batch);
    const float ordinary = replayLift({0, 1, 0}, {0, 1, 0}, 3.5f, 2);
    const float strong = replayLift({0, 1, 0}, {0, 1, 0}, 6.f, 2);
    check(strong > ordinary + .3f && strong < 2.1f, "stronger flicks gain height up to the assisted limit");
    replayLift({0, 0, 1}, {1, 0, 0}, 3.5f, 2);
    replayLift({0, 0, 1}, {0, 0, 1}, .3f, 2);

    MotionState batched;
    auto queuedStroke = [&]
    {
        batched.reset();
        constexpr std::uint64_t start = 1'000'000'000;
        batched.acceleration({0, 0, SDL_STANDARD_GRAVITY}, start);
        batched.update(.016f, start);
        for (int i = 1; i <= 6; ++i)
            batched.acceleration({0, 0, SDL_STANDARD_GRAVITY + (i <= 3 ? 4.f : -4.f)},
                                 start + i * 10'000'000);
    };
    queuedStroke();
    batched.update(.05f, 1'060'000'000);
    InputFrame batchedFrame;
    batched.applyMotion(batchedFrame, 25);
    check(batchedFrame.boardAcceleration == Vec3(0) && batchedFrame.liftSpeed > 1,
          "opposite phases arriving together keep their launch despite a zero average acceleration");
    queuedStroke();
    batched.calibrate();
    batched.update(.05f, 1'060'000'000);
    batched.applyMotion(batchedFrame, 25);
    check(batchedFrame.liftSpeed == 0, "calibration discards queued lift");
    queuedStroke();
    batched.update(.05f, 1'220'000'000);
    batched.applyMotion(batchedFrame, 25);
    check(batchedFrame.liftSpeed == 0, "a stale gesture is not replayed after a stall");

    MotionDiagnostics measured;
    measured.ready = true;
    measured.tilt = {.4f, -.2f};
    InputFrame narrow, wide;
    applyMotionTilt(narrow, measured, 5);
    applyMotionTilt(wide, measured, 50);
    check(narrow.tiltX != wide.tiltX && narrow.physicalTilt.right == wide.physicalTilt.right &&
              narrow.physicalTilt.forward == wide.physicalTilt.forward,
          "camera receives the calibrated angle independently of gameplay sensitivity");

    check(screenQuarterTurns(SDL_ORIENTATION_PORTRAIT, SDL_ORIENTATION_PORTRAIT) == 0 &&
              screenQuarterTurns(SDL_ORIENTATION_PORTRAIT, SDL_ORIENTATION_LANDSCAPE) == 1 &&
              screenQuarterTurns(SDL_ORIENTATION_PORTRAIT, SDL_ORIENTATION_LANDSCAPE_FLIPPED) == 3,
          "a phone counts screen turns from portrait");
    check(screenQuarterTurns(SDL_ORIENTATION_LANDSCAPE, SDL_ORIENTATION_LANDSCAPE) == 0 &&
              screenQuarterTurns(SDL_ORIENTATION_LANDSCAPE, SDL_ORIENTATION_PORTRAIT_FLIPPED) == 1 &&
              screenQuarterTurns(SDL_ORIENTATION_LANDSCAPE, SDL_ORIENTATION_PORTRAIT) == 3,
          "a landscape tablet counts screen turns from landscape");
    check(screenQuarterTurns(SDL_ORIENTATION_UNKNOWN, SDL_ORIENTATION_LANDSCAPE) == 0,
          "an unknown orientation leaves sensor axes unchanged");

    MotionState turning;
    turning.acceleration({0, 9.80665f, 0}, 1'000'000'000);
    turning.rotateScreen(1);
    turning.update(0.016f, 1'010'000'000);
    check(turning.diagnostics().acceleration.x < -9.8f && turning.diagnostics().acceleration.y == 0,
          "queued samples move to the turned screen axes");

    MotionState sensor;
    sensor.acceleration({0, 0, 9.80665f}, 1'000'000'000);
    sensor.update(0.016f, 1'010'000'000);
    check(sensor.diagnostics().ready, "fresh acceleration initializes orientation");
    sensor.update(0.016f, 1'600'000'000);
    check(!sensor.diagnostics().ready, "stale IMU data is rejected");
    const float turn = 20 * std::numbers::pi_v<float> / 180;
    sensor.acceleration({-9.80665f * std::sin(turn), 0, 9.80665f * std::cos(turn)}, 1'610'000'000);
    sensor.update(0.016f, 1'620'000'000);
    check(sensor.diagnostics().ready && std::abs(sensor.diagnostics().tilt.right - turn) < .001f,
          "a sensor pause keeps the calibrated neutral pose");
    sensor.reset();
    sensor.update(0.016f, 1'000'000'000);
    check(!sensor.diagnostics().ready && sensor.diagnostics().accelAgeSeconds == -1,
          "zero timestamp is missing data");
    sensor.acceleration({0, 0, 9.80665f}, 2'000'000'000);
    sensor.update(0.016f, 1'000'000'000);
    check(sensor.diagnostics().ready && sensor.diagnostics().accelAgeSeconds == 0,
          "future timestamps cannot underflow or reset calibration");
    sensor.angularVelocity({100, 100, 100}, 1'000'000'000);
    sensor.acceleration({0, 0, 9.80665f}, 2'400'000'000);
    sensor.update(0.016f, 2'500'000'000);
    check(sensor.diagnostics().ready && sensor.diagnostics().gyroAgeSeconds > 0.5f &&
              std::abs(sensor.diagnostics().tilt.right) < 1e-5f,
          "stale gyro is ignored while fresh acceleration remains usable");
    sensor.reset();
    sensor.acceleration({0, 0, 9.80665f}, 1'000'000'000);
    sensor.update(.016f, 1'010'000'000);
    sensor.acceleration({2, 0, 9.80665f}, 1'011'000'000);
    sensor.angularVelocity({0, 8, 0}, 1'011'000'000);
    sensor.acceleration({-2, 0, 9.80665f}, 1'015'000'000);
    sensor.angularVelocity({0, -8, 0}, 1'015'000'000);
    sensor.acceleration({5, 0, 9.80665f}, 1'013'000'000); // Late event.
    sensor.acceleration({std::nanf(""), 0, 0}, 1'017'000'000);
    sensor.update(.016f, 1'020'000'000);
    check(sensor.diagnostics().acceleration == Vec3(0, 0, 9.80665f) &&
              sensor.diagnostics().angularVelocity == Vec3(0) &&
              std::abs(sensor.diagnostics().tilt.right) < 1e-5f,
          "opposite IMU samples cancel across the frame and late or invalid readings do not bias them");
    sensor.acceleration({0, 0, 9.80665f}, 1'601'000'000);
    sensor.calibrate(); // Drop the unconsumed sample rather than refreshing held data.
    sensor.acceleration({std::nanf(""), 0, 0}, 1'605'000'000);
    sensor.update(.016f, 1'610'000'000);
    check(!sensor.diagnostics().ready && sensor.diagnostics().accelAgeSeconds > .5f,
          "calibration clears pending data and an invalid reading does not refresh the held sample");

    sensor.reset();
    sensor.acceleration({0, 0, 9.80665f}, 2'000'000'000);
    sensor.update(.016f, 2'000'000'000);
    sensor.acceleration({0, 0, -5}, 2'016'000'000);
    sensor.update(.016f, 2'016'000'000);
    InputFrame shove;
    sensor.applyMotion(shove, 25);
    check(shove.boardAcceleration.z < -14, "downward acceleration survives the tilt filter");
    sensor.update(.016f, 2'110'000'000);
    sensor.applyMotion(shove, 25);
    check(shove.available && shove.boardAcceleration == Vec3(0),
          "a missing reading ends the shove while the last tilt is still usable");

    std::printf("Strategy checks: %s\n", failures ? "FAILED" : "passed");
    return failures;
}

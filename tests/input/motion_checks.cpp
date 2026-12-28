#include "input/motion_state.h"
#include "input/strategies/device_motion_input.h"
#include "input_checks.h"
#include "play/simulation.h"
#include <SDL3/SDL.h>
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <numbers>
#include <utility>

namespace vt::checks
{
namespace
{
// Replay a soft 100 ms push and 100 ms brake at 120 Hz, batching raw samples as SDL does.
float replayLift(Vec3 neutral, Vec3 direction, float amplitude, int samplesPerFrame)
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
            board.step({input.tilt, 25, input.boardAcceleration, std::exchange(input.liftSpeed, 0.f)});
            airTicks = board.frame().floorContact ? 0 : airTicks + 1;
            longestFlight = std::max(longestFlight, airTicks);
            peak = std::max(peak, board.frame().riseAboveSupport / ballRadius);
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
}
} // namespace

void liftGestureChecks()
{
    for (int batch : {1, 2, 4})
        replayLift({0, 0, 1}, {0, 0, 1}, 3.5f, batch);
    const float ordinary = replayLift({0, 1, 0}, {0, 1, 0}, 3.5f, 2);
    const float strong = replayLift({0, 1, 0}, {0, 1, 0}, 6.f, 2);
    check(strong > ordinary + .3f && strong < 2.1f, "stronger flicks gain height up to the assisted limit");
    replayLift({0, 0, 1}, {1, 0, 0}, 3.5f, 2);
    replayLift({0, 0, 1}, {0, 0, 1}, .3f, 2);
}

void batchedStrokeChecks()
{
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
}

void cameraTiltChecks()
{
    MotionDiagnostics measured;
    measured.ready = true;
    measured.tilt = {.4f, -.2f};
    InputFrame narrow, wide;
    applyMotionTilt(narrow, measured, 5);
    applyMotionTilt(wide, measured, 50);
    check(narrow.tilt.x != wide.tilt.x && narrow.physicalTilt.right == wide.physicalTilt.right &&
              narrow.physicalTilt.forward == wide.physicalTilt.forward,
          "camera receives the calibrated angle independently of gameplay sensitivity");
}

void screenTurnChecks()
{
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
}

void sensorTimingChecks()
{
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
    sensor.discardPending();
    sensor.update(0.f, 1'630'000'000);
    check(!sensor.diagnostics().ready, "suspended input waits for fresh motion data");
    sensor.acceleration({0, 0, 9.80665f}, 1'640'000'000);
    sensor.update(.016f, 1'640'000'000);
    check(sensor.diagnostics().ready && std::abs(sensor.diagnostics().tilt.right) < .001f,
          "fresh gravity after a pause retains the original neutral pose");
    sensor.reset();
    for (unsigned i = 1; i <= 75; ++i)
    {
        sensor.acceleration(i <= 64 ? Vec3{4.903325f, 0, 8.4928f} : Vec3{0, 0, 9.80665f},
                            2'000'000'000ull + i * 10'000'000ull);
        sensor.discardPending();
    }
    sensor.acceleration({0, 0, 9.80665f}, 2'760'000'000ull);
    sensor.update(0.f, 2'760'000'000ull);
    check(sensor.diagnostics().ready && std::abs(sensor.diagnostics().tilt.right) < .001f,
          "loading movements cannot calibrate the first playable frame");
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
}

void sampleAveragingChecks()
{
    MotionState sensor;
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
}

void shoveEndChecks()
{
    MotionState sensor;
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
}
} // namespace vt::checks

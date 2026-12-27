#include "input_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"gamepad-sources", gamepadSourceChecks},
    {"gamepad-stick", gamepadStickChecks},
    {"gamepad-shove", gamepadShoveChecks},
    {"gamepad-sensors", gamepadSensorChecks},
    {"gamepad-handles", gamepadHandleChecks},
    {"rolling-rumble", rollingRumbleChecks},
    {"impact-rumble", impactRumbleChecks},
    {"wall-rumble", wallRumbleChecks},
    {"keyboard-tilt", keyboardTiltChecks},
    {"keyboard", keyboardChecks},
    {"mouse", mouseChecks},
    {"lift-gesture", liftGestureChecks},
    {"batched-strokes", batchedStrokeChecks},
    {"camera-tilt", cameraTiltChecks},
    {"screen-turns", screenTurnChecks},
    {"sensor-timing", sensorTimingChecks},
    {"sample-averaging", sampleAveragingChecks},
    {"shove-end", shoveEndChecks},
    {"motion-estimator", motionEstimatorChecks},
    {"pinch", pinchChecks},
    {"strategy-replacement", strategyReplacementChecks},
    {"manual-selection", manualSelectionChecks},
};
} // namespace

int main(int argc, char** argv)
{
    SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
    if (!SDL_Init(SDL_INIT_GAMEPAD | SDL_INIT_SENSOR))
    {
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
        return 1;
    }
    const int result = runTopics("Input", topics, argc, argv);
    SDL_Quit();
    return result;
}

#include "input_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"keyboard-tilt", keyboardTiltChecks},
    {"keyboard", keyboardChecks},
    {"mouse", mouseChecks},
    {"strategy-replacement", strategyReplacementChecks},
    {"manual-selection", manualSelectionChecks},
    {"gamepad-sources", gamepadSourceChecks},
    {"gamepad-stick", gamepadStickChecks},
    {"gamepad-shove", gamepadShoveChecks},
    {"gamepad-sensors", gamepadSensorChecks},
    {"gamepad-handles", gamepadHandleChecks},
    {"rolling-rumble", rollingRumbleChecks},
    {"impact-rumble", impactRumbleChecks},
    {"wall-rumble", wallRumbleChecks},
    {"lift-gesture", liftGestureChecks},
    {"batched-strokes", batchedStrokeChecks},
    {"camera-tilt", cameraTiltChecks},
    {"screen-turns", screenTurnChecks},
    {"sensor-timing", sensorTimingChecks},
    {"sample-averaging", sampleAveragingChecks},
    {"shove-end", shoveEndChecks},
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
    const int result = runTopics("Input contract", topics, argc, argv);
    SDL_Quit();
    return result;
}

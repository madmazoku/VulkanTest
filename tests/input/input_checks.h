#pragma once
#include "check.h"
#include "input/input_system.h"
#include <SDL3/SDL.h>
namespace vt::checks
{
// Like expect, but a failure also shows the last SDL error.
inline void check(bool condition, const char* message,
                  std::source_location where = std::source_location::current())
{
    if (!condition)
        std::fprintf(stderr, "SDL: %s\n", SDL_GetError());
    expect(condition, message, where);
}

// gamepad_checks.cpp
void gamepadSourceChecks();
void gamepadStickChecks();
void gamepadShoveChecks();
void gamepadSensorChecks();
void gamepadHandleChecks();

// haptics_checks.cpp
void rollingRumbleChecks();
void impactRumbleChecks();
void wallRumbleChecks();

// keyboard_mouse_checks.cpp
void keyboardTiltChecks();
void keyboardChecks();
void mouseChecks();

// motion_checks.cpp
void liftGestureChecks();
void batchedStrokeChecks();
void cameraTiltChecks();
void screenTurnChecks();
void sensorTimingChecks();
void sampleAveragingChecks();
void shoveEndChecks();

// motion_estimator_checks.cpp
void motionEstimatorChecks();

// pinch_checks.cpp
void pinchChecks();

// selection_checks.cpp
void strategyReplacementChecks();
void manualSelectionChecks();
} // namespace vt::checks

#pragma once

#include "input/input_strategy.h"
#include "input/motion_state.h"
#include <SDL3/SDL.h>

namespace vt
{

// Quarter turns of the screen from the natural pose, as in Display.getRotation().
int screenQuarterTurns(SDL_DisplayOrientation natural, SDL_DisplayOrientation current);

// Owns the device accelerometer and optional gyroscope exposed by the SDL sensor backend.
// Touch menu actions arrive separately through InputSystem::trigger/addZoom.
class DeviceMotionInput final : public IInputStrategy
{
  public:
    DeviceMotionInput();
    ~DeviceMotionInput() override;
    DeviceMotionInput(const DeviceMotionInput&) = delete;
    DeviceMotionInput& operator=(const DeviceMotionInput&) = delete;
    DeviceMotionInput(DeviceMotionInput&&) = delete;
    DeviceMotionInput& operator=(DeviceMotionInput&&) = delete;
    InputSource source() const override
    {
        return InputSource::DeviceMotion;
    }
    void onEvent(const SDL_Event& event) override;
    InputFrame getFrame(const InputUpdate& update) override;
    bool activate() override;
    void deactivate() override;
    void discardPending() override;
    void calibrate() override;
    const MotionDiagnostics* diagnostics() const override;

  private:
    void scan();
    void followScreen();
    int screenTurns_ = 0;
    SDL_Sensor* acceleration_ = nullptr;
    SDL_Sensor* gyro_ = nullptr;
    MotionState motion_;
};

} // namespace vt

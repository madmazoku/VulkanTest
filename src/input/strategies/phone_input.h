#pragma once

#include "input/input_strategy.h"
#include "input/motion_state.h"
#include <SDL3/SDL.h>

namespace vt
{

// Compiled and registered only for Android. It owns the phone's IMU handles.
// Touch menu actions arrive separately through InputSystem::trigger/addZoom.
class PhoneInput final : public IInputStrategy
{
  public:
    PhoneInput();
    ~PhoneInput() override;
    PhoneInput(const PhoneInput&) = delete;
    PhoneInput& operator=(const PhoneInput&) = delete;
    PhoneInput(PhoneInput&&) = delete;
    PhoneInput& operator=(PhoneInput&&) = delete;
    InputSource source() const override
    {
        return InputSource::PhoneMotion;
    }
    void onEvent(const SDL_Event& event) override;
    InputFrame getFrame(const InputUpdate& update) override;
    void calibrate() override;
    const MotionDiagnostics* diagnostics() const override;

  private:
    void scan();
    SDL_Sensor* acceleration_ = nullptr;
    SDL_Sensor* gyro_ = nullptr;
    MotionState motion_;
};

} // namespace vt

#pragma once

#include "input/motion_state.h"
#include "input/strategies/gamepad_input.h"

namespace vt
{

// SDL exposes DualSense and Steam Deck IMU data through the same sensor API.
class GamepadMotionInput final : public GamepadInput
{
  public:
    static SDL_SensorType accelerometerFor(SDL_Gamepad* pad);
    explicit GamepadMotionInput(GamepadHandle handle);
    ~GamepadMotionInput() override;
    bool activate() override;
    void deactivate() override;
    InputSource source() const override
    {
        return InputSource::GamepadMotion;
    }
    void onEvent(const SDL_Event& event) override;
    InputFrame getFrame(const InputUpdate& update) override;
    void discardPending() override;
    void calibrate() override;
    const MotionDiagnostics* diagnostics() const override;

  private:
    SDL_SensorType accelType_, gyroType_;
    MotionState motion_;
    bool active_ = false;
    bool builtIn_ = false;
};

} // namespace vt

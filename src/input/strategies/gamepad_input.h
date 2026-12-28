#pragma once

#include "input/gamepad_handle.h"
#include "input/input_strategy.h"

namespace vt
{

// Common ownership and button bindings for the two gamepad strategies.
// The selected strategy owns the handle; no parallel device reader exists.
class GamepadInput : public IInputStrategy
{
  public:
    explicit GamepadInput(GamepadHandle handle);
    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;
    void onEvent(const SDL_Event& event) override;
    void discardPending() override;
    bool connected() const override;
    InputSelection selection() const override
    {
        return {source(), SDL_GetGamepadID(pad())};
    }
    const MotionDiagnostics* diagnostics() const override;

  protected:
    InputFrame commandFrame(const InputUpdate& update);
    SDL_Gamepad* pad() const
    {
        return handle_.get();
    }
    MotionDiagnostics deviceInfo_;

  private:
    GamepadHandle handle_;
    ActionFlags pendingPresses_{};
};

} // namespace vt

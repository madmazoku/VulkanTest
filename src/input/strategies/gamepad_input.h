#pragma once

#include "input/action_tracker.h"
#include "input/input_strategy.h"
#include <SDL3/SDL.h>

namespace vt
{

// Common ownership and button bindings for the two gamepad strategies.
// The selected strategy owns the handle; no parallel device reader exists.
class GamepadInput : public IInputStrategy
{
  public:
    explicit GamepadInput(SDL_Gamepad* pad);
    ~GamepadInput() override;
    GamepadInput(const GamepadInput&) = delete;
    GamepadInput& operator=(const GamepadInput&) = delete;
    GamepadInput(GamepadInput&&) = delete;
    GamepadInput& operator=(GamepadInput&&) = delete;
    void onEvent(const SDL_Event& event) override;
    void discardPending() override;
    bool connected() const override;
    const MotionDiagnostics* diagnostics() const override;

  protected:
    InputFrame commandFrame(const InputUpdate& update);
    SDL_Gamepad* pad_;
    MotionDiagnostics deviceInfo_;

  private:
    ActionTracker actions_;
    ActionFlags pendingPresses_{};
};

} // namespace vt

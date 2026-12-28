#pragma once

#include "input/input_strategy.h"
#include <optional>

namespace vt
{

// Owns exactly one strategy. Selection changes on request or device disconnection.
class InputSystem
{
  public:
    InputSystem();
    explicit InputSystem(InputStrategyFactory factory);

    // nullopt selects Auto. An unavailable explicit choice leaves the current strategy intact.
    bool selectSource(std::optional<InputSelection> requested);
    std::optional<InputSelection> requestedSource() const
    {
        return requested_;
    }

    void onEvent(const SDL_Event& event);
    // Call instead of poll() while a level loads. Motion samples and the neutral pose are kept.
    void discardPending();
    InputFrame poll(float deltaSeconds, InputContext context = {});
    void trigger(Action action);
    void addZoom(float delta);
    const MotionDiagnostics& diagnostics() const;

    float maxAngleDegrees = 25;

  private:
    std::unique_ptr<IInputStrategy> activateAuto();
    InputStrategyFactory factory_;
    std::optional<InputSelection> requested_;
    std::unique_ptr<IInputStrategy> strategy_;
    ActionFlags uiPresses_{};
    float uiZoom_ = 0;
    MotionDiagnostics noSensors_;
};

} // namespace vt

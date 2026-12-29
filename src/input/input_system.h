#pragma once

#include "input/input_strategy.h"
#include <optional>
#include <span>
#include <utility>

namespace vt
{

enum class SourceSelectionResult
{
    Selected,
    Retained, // Requested source failed, the old strategy still works.
    Fallback  // The old strategy could not be restored; Auto selected a replacement.
};

// Owns exactly one strategy. Selection changes on request or device disconnection.
class InputSystem
{
  public:
    InputSystem();
    explicit InputSystem(InputStrategyFactory factory,
                         std::function<std::vector<InputOption>()> sources = {});

    // nullopt selects Auto. An unavailable explicit choice leaves the current strategy intact.
    SourceSelectionResult selectSource(std::optional<InputSelection> requested);
    std::optional<InputSelection> requestedSource() const
    {
        return requested_;
    }

    void onEvent(const SDL_Event& event);
    // Call instead of poll() while a level loads. Pending motion samples are dropped, the neutral pose is
    // kept.
    void discardPending();
    InputFrame poll(float deltaSeconds, InputContext context = {});
    void trigger(Action action);
    // True once after the active device was disconnected and poll() chose another source.
    bool takeDeviceLoss()
    {
        return std::exchange(deviceLost_, false);
    }
    void addZoom(float delta);
    const MotionDiagnostics& diagnostics() const;

    float maxAngleDegrees() const
    {
        return maxAngleDegrees_;
    }
    void setMaxAngleDegrees(float angle);

  private:
    std::vector<InputSelection> candidatesFor(std::optional<InputSelection> requested) const;
    std::unique_ptr<IInputStrategy> tryActivate(std::span<const InputSelection> candidates,
                                                bool& deactivated);
    std::unique_ptr<IInputStrategy> activateAuto();
    InputStrategyFactory factory_;
    std::function<std::vector<InputOption>()> sources_;
    float maxAngleDegrees_ = defaultTiltDegrees;
    std::optional<InputSelection> requested_;
    std::unique_ptr<IInputStrategy> strategy_;
    ActionFlags uiPresses_{};
    float uiZoom_ = 0;
    bool deviceLost_ = false;
    MotionDiagnostics noSensors_;
};

} // namespace vt

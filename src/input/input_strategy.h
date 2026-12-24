#pragma once

#include "input_frame.h"
#include <functional>
#include <memory>
#include <optional>
#include <vector>

union SDL_Event;

namespace vt
{

class IInputStrategy
{
  public:
    virtual ~IInputStrategy() = default;
    virtual InputSource source() const = 0;
    virtual void onEvent(const SDL_Event& event) = 0;
    virtual InputFrame getFrame(const InputUpdate& update) = 0;
    virtual bool connected() const
    {
        return true;
    }
    // Forgets queued input while play is unavailable. Held buttons must not become new presses later.
    virtual void discardPending() {}
    // Called after destroying the previous owner; reapplies device state shared by SDL gamepad handles.
    virtual void activate() {}
    virtual void calibrate() {}
    virtual const MotionDiagnostics* diagnostics() const
    {
        return nullptr;
    }
};

// Enumerates capabilities only when the Settings source menu is opened.
std::vector<InputOption> availableSdlInputSources();

using InputStrategyFactory = std::function<std::unique_ptr<IInputStrategy>(std::optional<InputSelection>)>;
std::unique_ptr<IInputStrategy> makeSdlInputStrategy(std::optional<InputSelection> requested = std::nullopt);

} // namespace vt

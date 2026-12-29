#pragma once

#include "input/input_frame.h"
#include <functional>
#include <memory>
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
    // Forgets queued input while play is unavailable.
    virtual void discardPending() {}
    // Only one strategy may enable shared device state at a time.
    virtual InputSelection selection() const
    {
        return source();
    }
    virtual bool activate()
    {
        return true;
    }
    virtual void deactivate() {}
    virtual void calibrate() {}
    virtual const MotionDiagnostics* diagnostics() const
    {
        return nullptr;
    }
};

// Enumerates capabilities at selection time or when the Settings source menu is opened.
std::vector<InputOption> availableSdlInputSources();

// Returns nullptr when there is no such device.
using InputStrategyFactory = std::function<std::unique_ptr<IInputStrategy>(InputSelection)>;
std::unique_ptr<IInputStrategy> makeSdlInputStrategy(InputSelection requested);

} // namespace vt

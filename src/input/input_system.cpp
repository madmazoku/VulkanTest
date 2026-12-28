#include "input/input_system.h"
#include <stdexcept>
#include <utility>

namespace vt
{

namespace
{
// Auto takes the first source that works. A held device is the most natural controller, so Android tries
// its own sensors first. On other systems a gamepad comes before them.
constexpr InputSource autoOrder[] = {
#ifdef __ANDROID__
    InputSource::DeviceMotion, InputSource::GamepadMotion, InputSource::Stick,
#else
    InputSource::GamepadMotion, InputSource::Stick, InputSource::DeviceMotion,
#endif
    InputSource::Mouse, InputSource::Keyboard};
} // namespace

InputSystem::InputSystem() : InputSystem(makeSdlInputStrategy) {}

InputSystem::InputSystem(InputStrategyFactory factory) : factory_(std::move(factory))
{
    strategy_ = activateAuto();
    noSensors_.name = "No motion sensors for this input";
}

// Auto falls back only at selection time, never because a sensor sample arrives late.
std::unique_ptr<IInputStrategy> InputSystem::activateAuto()
{
    for (const auto source : autoOrder)
    {
        auto candidate = factory_(source);
        if (candidate && candidate->activate())
            return candidate;
    }
    throw std::runtime_error("No input strategy could be activated");
}

bool InputSystem::selectSource(std::optional<InputSelection> requested)
{
    if (requested)
    {
        auto replacement = factory_(*requested);
        if (!replacement)
            return false;
        strategy_->deactivate();
        if (!replacement->activate())
        {
            replacement.reset();
            if (!strategy_->activate())
            {
                strategy_.reset();
                strategy_ = activateAuto();
                requested_.reset();
            }
            return false;
        }
        strategy_ = std::move(replacement);
    }
    else
    {
        strategy_->deactivate();
        strategy_ = activateAuto();
    }
    requested_ = requested;
    uiPresses_ = {};
    uiZoom_ = 0;
    return true;
}

void InputSystem::onEvent(const SDL_Event& event)
{
    strategy_->onEvent(event);
}

void InputSystem::discardPending()
{
    strategy_->discardPending();
    uiPresses_ = {};
    uiZoom_ = 0;
}

InputFrame InputSystem::poll(float deltaSeconds, InputContext context)
{
    if (!strategy_->connected())
    {
        strategy_.reset();
        requested_.reset();
        strategy_ = activateAuto();
    }

    InputFrame frame = strategy_->getFrame({deltaSeconds, maxAngleDegrees, context});
    for (std::size_t i = 0; i < actionCount; ++i)
    {
        frame.presses[i] = context.focused && (frame.presses[i] || uiPresses_[i]);
    }
    frame.zoomDelta = context.focused ? frame.zoomDelta + uiZoom_ : 0;
    uiPresses_ = {};
    uiZoom_ = 0;

    if (frame.pressed(Action::Calibrate))
    {
        strategy_->calibrate();
    }
    if (frame.pressed(Action::Calibrate) || !context.focused || !frame.available)
    {
        frame.tilt = {};
        frame.physicalTilt = {};
        frame.boardAcceleration = {};
        frame.liftSpeed = 0;
        frame.presses[actionIndex(Action::Hop)] = false;
    }
    if (!context.focused)
    {
        frame.available = false;
        frame.presses = {};
    }
    return frame;
}

void InputSystem::trigger(Action action)
{
    const auto index = actionIndex(action);
    if (index < actionCount)
    {
        uiPresses_[index] = true;
    }
}

void InputSystem::addZoom(float delta)
{
    uiZoom_ += delta;
}

const MotionDiagnostics& InputSystem::diagnostics() const
{
    const auto* data = strategy_->diagnostics();
    return data ? *data : noSensors_;
}

} // namespace vt

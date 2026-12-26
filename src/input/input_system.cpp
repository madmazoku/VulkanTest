#include "input/input_system.h"
#include <stdexcept>
#include <utility>

namespace vt
{

const char* sourceName(InputSource source)
{
    constexpr const char* names[] = {"Device motion", "Controller motion", "Controller stick",
                                     "Mouse (right-drag)", "Keyboard (WASD / arrows)"};
    const auto index = static_cast<std::size_t>(source);
    return index < std::size(names) ? names[index] : "Unknown";
}

InputSystem::InputSystem() : InputSystem(makeSdlInputStrategy) {}

InputSystem::InputSystem(InputStrategyFactory factory)
    : factory_(std::move(factory)), strategy_(factory_(std::nullopt))
{
    if (!strategy_)
    {
        throw std::runtime_error("Input factory returned no strategy");
    }
    strategy_->activate();
    noSensors_.name = "No motion sensors for this input";
}

bool InputSystem::selectSource(std::optional<InputSelection> requested)
{
    auto replacement = factory_(requested);
    if (!replacement)
    {
        return false;
    }
    strategy_ = std::move(replacement);
    strategy_->activate();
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
        strategy_ = factory_(std::nullopt);
        if (!strategy_)
        {
            throw std::runtime_error("Input factory returned no strategy");
        }
        strategy_->activate();
    }

    InputFrame frame = strategy_->getFrame({deltaSeconds, maxAngleDegrees, context});
    for (std::size_t i = 0; i < actionCount; ++i)
    {
        frame.actions[i].pressed = context.focused && (frame.actions[i].pressed || uiPresses_[i]);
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
        frame.tiltX = frame.tiltY = 0;
        frame.physicalTilt = {};
        frame.boardAcceleration = {};
        frame.liftSpeed = 0;
        frame.actions[actionIndex(Action::Hop)] = {};
    }
    if (!context.focused)
    {
        frame.available = false;
        frame.actions = {};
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

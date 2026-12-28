#include "input/input_system.h"
#include <algorithm>
#include <cmath>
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

InputSystem::InputSystem() : InputSystem(makeSdlInputStrategy, availableSdlInputSources) {}

InputSystem::InputSystem(InputStrategyFactory factory, std::function<std::vector<InputOption>()> sources)
    : factory_(std::move(factory)), sources_(std::move(sources))
{
    strategy_ = activateAuto();
    noSensors_.name = "No motion sensors for this input";
}

// Auto falls back only at selection time, never because a sensor sample arrives late.
std::unique_ptr<IInputStrategy> InputSystem::activateAuto()
{
    std::vector<InputSelection> candidates;
    if (sources_)
    {
        const auto options = sources_();
        for (const auto source : autoOrder)
            for (const auto& option : options)
                if (option.selection.source == source)
                    candidates.push_back(option.selection);
        // Keyboard is the last resort even when SDL reports no physical keyboard.
        if (candidates.empty() || candidates.back().source != InputSource::Keyboard)
            candidates.emplace_back(InputSource::Keyboard);
    }
    else
        for (const auto source : autoOrder)
            candidates.emplace_back(source);

    for (const auto& selection : candidates)
    {
        auto candidate = factory_(selection);
        if (candidate && candidate->activate())
            return candidate;
    }
    throw std::runtime_error("No input strategy could be activated");
}

bool InputSystem::selectSource(std::optional<InputSelection> requested)
{
    if (requested)
    {
        std::vector<InputSelection> candidates;
        if (requested->deviceId == 0 && sources_)
        {
            for (const auto& option : sources_())
                if (option.selection.source == requested->source)
                    candidates.push_back(option.selection);
        }
        if (candidates.empty())
            candidates.push_back(*requested);

        std::unique_ptr<IInputStrategy> replacement;
        bool deactivated = false;
        for (const auto& selection : candidates)
        {
            auto candidate = factory_(selection);
            if (!candidate)
                continue;
            if (!deactivated)
            {
                strategy_->deactivate();
                deactivated = true;
            }
            if (candidate->activate())
            {
                replacement = std::move(candidate);
                break;
            }
        }
        if (!replacement)
        {
            if (deactivated && !strategy_->activate())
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

void InputSystem::setMaxAngleDegrees(float angle)
{
    maxAngleDegrees_ =
        std::isfinite(angle) ? std::clamp(angle, minTiltDegrees, maxTiltDegrees) : defaultTiltDegrees;
}

InputFrame InputSystem::poll(float deltaSeconds, InputContext context)
{
    if (!strategy_->connected())
    {
        strategy_.reset();
        requested_.reset();
        strategy_ = activateAuto();
        deviceLost_ = true;
    }

    InputFrame frame = strategy_->getFrame({deltaSeconds, maxAngleDegrees_, context});
    const ActionFlags pendingUi = std::exchange(uiPresses_, {});
    const float pendingZoom = std::exchange(uiZoom_, 0.f);
    if (!context.focused)
    {
        frame.available = false;
        frame.presses = {};
        frame.zoomDelta = 0;
        frame.tilt = {};
        frame.physicalTilt = {};
        frame.boardAcceleration = {};
        frame.liftSpeed = 0;
        return frame;
    }

    for (std::size_t i = 0; i < actionCount; ++i)
        frame.presses[i] = frame.presses[i] || pendingUi[i];
    frame.zoomDelta += pendingZoom;

    if (frame.pressed(Action::Calibrate))
        strategy_->calibrate();
    if (frame.pressed(Action::Calibrate) || !frame.available)
    {
        frame.tilt = {};
        frame.physicalTilt = {};
        frame.boardAcceleration = {};
        frame.liftSpeed = 0;
        frame.presses[actionIndex(Action::Hop)] = false;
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

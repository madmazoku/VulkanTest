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

// A type without a device ID can offer several physical devices.
std::vector<InputSelection> InputSystem::candidatesFor(std::optional<InputSelection> requested) const
{
    if (requested && (requested->deviceId || !sources_))
        return {*requested};
    std::vector<InputSelection> candidates;
    const auto options = sources_ ? sources_() : std::vector<InputOption>{};
    const auto addKind = [&](InputSource source)
    {
        for (const auto& option : options)
            if (option.selection.source == source)
                candidates.push_back(option.selection);
    };
    if (requested)
    {
        addKind(requested->source);
        if (candidates.empty())
            candidates.push_back(*requested);
        return candidates;
    }
    for (const auto source : autoOrder)
        if (sources_)
            addKind(source);
        else
            candidates.emplace_back(source);
    // The last resort works even without a physical keyboard.
    if (candidates.empty() || candidates.back().source != InputSource::Keyboard)
        candidates.emplace_back(InputSource::Keyboard);
    return candidates;
}

// Only the selected candidate may enable the shared SDL device state.
std::unique_ptr<IInputStrategy> InputSystem::tryActivate(std::span<const InputSelection> candidates,
                                                         bool& deactivated)
{
    for (const auto& selection : candidates)
    {
        auto candidate = factory_(selection);
        if (!candidate)
            continue;
        if (strategy_ && !deactivated)
        {
            strategy_->deactivate();
            deactivated = true;
        }
        if (candidate->activate())
            return candidate;
    }
    return {};
}

std::unique_ptr<IInputStrategy> InputSystem::activateAuto()
{
    bool deactivated = false;
    auto result = tryActivate(candidatesFor({}), deactivated);
    if (!result)
        throw std::runtime_error("No input strategy could be activated");
    return result;
}

SourceSelectionResult InputSystem::selectSource(std::optional<InputSelection> requested)
{
    bool deactivated = false;
    if (auto replacement = tryActivate(candidatesFor(requested), deactivated))
    {
        strategy_ = std::move(replacement);
        requested_ = requested;
        discardPending();
        return SourceSelectionResult::Selected;
    }
    if (!deactivated)
        return SourceSelectionResult::Retained;
    if (strategy_->activate())
    {
        discardPending();
        return SourceSelectionResult::Retained;
    }
    strategy_.reset();
    strategy_ = activateAuto();
    requested_.reset();
    discardPending();
    deviceLost_ = true;
    return SourceSelectionResult::Fallback;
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
        discardPending();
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

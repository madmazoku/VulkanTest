#include "input_checks.h"
#include <SDL3/SDL.h>
#include <memory>
#include <optional>
#include <utility>

namespace vt::checks
{
namespace
{
struct Probe
{
    InputFrame frame;
    bool attached = true;
    int frames = 0;
    int events = 0;
    int calibrations = 0;
    int destroyed = 0;
};

class ProbeInput final : public IInputStrategy
{
  public:
    explicit ProbeInput(std::shared_ptr<Probe> state) : state_(std::move(state)) {}
    ~ProbeInput() override
    {
        ++state_->destroyed;
    }
    InputSource source() const override
    {
        return state_->frame.source;
    }
    bool connected() const override
    {
        return state_->attached;
    }
    void onEvent(const SDL_Event&) override
    {
        ++state_->events;
    }
    InputFrame getFrame(const InputUpdate&) override
    {
        ++state_->frames;
        return state_->frame;
    }
    void calibrate() override
    {
        ++state_->calibrations;
    }

  private:
    std::shared_ptr<Probe> state_;
};
} // namespace

void strategyReplacementChecks()
{
    // Exactly one strategy is constructed, receives events and supplies frames.
    auto first = std::make_shared<Probe>();
    auto second = std::make_shared<Probe>();
    first->frame.source = InputSource::GamepadMotion;
    first->frame.available = true;
    first->frame.tilt.x = 0.5f;
    first->frame.boardAcceleration = {0, 0, -12};
    second->frame.source = InputSource::Mouse;
    second->frame.available = true;
    int selections = 0;
    {
        InputSystem input([&](auto)
                          { return std::make_unique<ProbeInput>(selections++ == 0 ? first : second); });
        SDL_Event event{};
        input.onEvent(event);
        for (int i = 0; i < 30; ++i)
        {
            input.poll(0.016f);
        }
        check(selections == 1 && first->frames == 30 && second->frames == 0,
              "startup selects one strategy; alternatives are not polled");
        check(input.poll(0.016f, {false, false, false}).boardAcceleration == Vec3(0),
              "background input cannot apply a stale shove");
        check(selections == 1, "focus loss does not trigger device selection");
        first->frame.available = false;
        check(!input.poll(0.016f).available && selections == 1,
              "stale sensor samples do not mean controller disconnection");
        first->frame.available = true;
        input.trigger(Action::Calibrate);
        auto frame = input.poll(0.016f);
        check(first->calibrations == 1 && second->calibrations == 0 && frame.tilt.x == 0 &&
                  frame.boardAcceleration == Vec3(0),
              "only active strategy is calibrated");
        const int oldFrames = first->frames;
        check(!input.takeDeviceLoss(), "a working device is not lost");
        first->attached = false;
        frame = input.poll(0.016f);
        check(input.takeDeviceLoss() && !input.takeDeviceLoss(), "the loss of a device is reported once");
        check(selections == 2 && first->destroyed == 1 && frame.source == InputSource::Mouse,
              "disconnect destroys old strategy and selects replacement");
        input.onEvent(event);
        input.poll(0.016f);
        check(first->frames == oldFrames && first->events == 1 && second->events == 1,
              "old strategy receives no further frames or events");
        check(selections == 2, "healthy replacement is not reselected every frame");
    }
    check(second->destroyed == 1, "active strategy is released with the input system");
}

void manualSelectionChecks()
{
    // Manual selection replaces only the active strategy; failure preserves it.
    auto state = std::make_shared<Probe>();
    state->frame.source = InputSource::Keyboard;
    state->frame.available = true;
    int calls = 0;
    InputSystem input(
        [&](InputSelection requested) -> std::unique_ptr<IInputStrategy>
        {
            ++calls;
            if (requested.source == InputSource::DeviceMotion)
                return nullptr;
            return std::make_unique<ProbeInput>(state);
        });
    input.trigger(Action::Settings);
    input.trigger(Action::Hop);
    input.addZoom(1);
    check(input.selectSource(InputSource::Keyboard) == SourceSelectionResult::Selected,
          "manual selection succeeds");
    auto frame = input.poll(0.016f);
    check(input.requestedSource() == InputSource::Keyboard && !frame.pressed(Action::Settings) &&
              !frame.pressed(Action::Hop) && frame.zoomDelta == 0,
          "selection clears pending UI commands");
    check(input.selectSource(InputSource::DeviceMotion) == SourceSelectionResult::Retained &&
              input.requestedSource() == InputSource::Keyboard,
          "unavailable choice preserves the current selection");
    const int previousCalls = calls;
    input.poll(0.016f);
    check(calls == previousCalls, "manual choice is not recreated every frame");
    state->attached = false;
    input.poll(0.016f);
    check(!input.requestedSource(), "device loss returns to Auto");
    check(input.selectSource(std::nullopt) == SourceSelectionResult::Selected && !input.requestedSource(),
          "Auto can be selected explicitly");
}
} // namespace vt::checks

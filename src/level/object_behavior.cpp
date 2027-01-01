#include "level/object_behavior.h"
#include "level/board_error.h"
#include "level/level_definition.h"
#include <cmath>

namespace vt
{
namespace
{
class Start final : public ObjectBehavior
{
  public:
    void onRunStart(RunControl& run) const override
    {
        if (!run.respawnHere())
            throw BoardError("The start altar has no safe respawn point");
    }
    bool startsRun() const override
    {
        return true;
    }
};

class Checkpoint final : public CaptureBehavior
{
  public:
    using CaptureBehavior::CaptureBehavior;

  protected:
    bool canCapture(const RunControl& run) const override
    {
        return !run.respawnsHere();
    }
    void onCaptured(RunControl& run) const override
    {
        if (run.respawnHere())
            run.captureCheckpoint();
    }
};

class Finish final : public CaptureBehavior
{
  public:
    Finish(float seconds, float maxSpeed) : CaptureBehavior(seconds), maxSpeed_(maxSpeed)
    {
        if (!(maxSpeed >= 0))
            throw BoardError("The speed limit of a finish cannot be negative");
    }

  protected:
    bool canCapture(const RunControl& run) const override
    {
        return run.ballSpeed() <= maxSpeed_;
    }
    void onCaptured(RunControl& run) const override
    {
        run.finish();
    }

  private:
    float maxSpeed_;
};

unsigned captureTicks(float seconds)
{
    const float ticks = std::round(seconds * float(boardTicksPerSecond));
    if (!std::isfinite(ticks) || ticks < 1)
        throw BoardError("A capture needs at least one step of the simulation");
    return static_cast<unsigned>(ticks);
}
} // namespace

CaptureBehavior::CaptureBehavior(float seconds) : ticks_(captureTicks(seconds)) {}

void CaptureBehavior::onEnter(RunControl& run) const
{
    run.listenToTicks(true);
}

void CaptureBehavior::onLeave(RunControl& run) const
{
    run.listenToTicks(false);
    run.counter() = 0;
    run.showProgress(0);
}

void CaptureBehavior::onTick(RunControl& run) const
{
    const auto ready = [&] { return run.ballOnFloor() && canCapture(run); };
    auto& held = run.counter();
    if (ready() && held < ticks_ && ++held == ticks_)
        onCaptured(run);
    // The capture itself may have changed the answer.
    if (!ready())
        held = 0;
    run.showProgress(float(held) / float(ticks_));
}

std::shared_ptr<const ObjectBehavior> startBehavior()
{
    return std::make_shared<const Start>();
}

std::shared_ptr<const ObjectBehavior> checkpointBehavior(float seconds)
{
    return std::make_shared<const Checkpoint>(seconds);
}

std::shared_ptr<const ObjectBehavior> finishBehavior(float seconds, float maxSpeed)
{
    return std::make_shared<const Finish>(seconds, maxSpeed);
}
} // namespace vt

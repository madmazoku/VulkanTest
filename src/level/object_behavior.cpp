#include "level/object_behavior.h"
#include "level/board_error.h"
#include "level/level_definition.h"
#include <algorithm>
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
    bool armed(const RunControl& run) const override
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
    using CaptureBehavior::CaptureBehavior;

  protected:
    void onCaptured(RunControl& run) const override
    {
        run.finish();
    }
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

void CaptureBehavior::onSiteStay(RunControl& run, unsigned ticks) const
{
    if (ticks == ticks_ && armed(run))
        onCaptured(run);
    run.showProgress(armed(run) ? std::min(1.f, float(ticks) / float(ticks_)) : 0.f);
}

void CaptureBehavior::onSiteLeave(RunControl& run) const
{
    run.showProgress(0);
}

std::shared_ptr<const ObjectBehavior> startBehavior()
{
    return std::make_shared<const Start>();
}

std::shared_ptr<const ObjectBehavior> checkpointBehavior(float seconds)
{
    return std::make_shared<const Checkpoint>(seconds);
}

std::shared_ptr<const ObjectBehavior> finishBehavior(float seconds)
{
    return std::make_shared<const Finish>(seconds);
}
} // namespace vt

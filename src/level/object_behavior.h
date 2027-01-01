#pragma once

#include <memory>

namespace vt
{
// What an object may change in the current run. The simulation implements it for each object in turn.
class RunControl
{
  public:
    // Select the centre of the object if a sphere can safely respawn there.
    virtual bool respawnHere() = 0;
    virtual bool respawnsHere() const = 0;
    // Remembers that the object was visited and reports it.
    virtual void captureCheckpoint() = 0;
    // Stops the ball and the clock.
    virtual void finish() = 0;
    // How far the object is with what it does, from 0 to 1. The drawing reads it in every frame.
    virtual void showProgress(float share) = 0;

  protected:
    ~RunControl() = default;
};

// What an object does in a run. By default it ignores every event. Objects share a behaviour and it never
// changes: everything that belongs to a run is kept there and reached through RunControl.
class ObjectBehavior
{
  public:
    virtual ~ObjectBehavior() = default;
    // The run starts. The ball is not on the board yet.
    virtual void onRunStart(RunControl&) const {}
    // The ball has come to the site of the object.
    virtual void onSiteEnter(RunControl&) const {}
    // On every step while the ball is there, also on the first. The ticks count them from one.
    virtual void onSiteStay(RunControl&, unsigned /*ticks*/) const {}
    virtual void onSiteLeave(RunControl&) const {}
    // Whether the ball starts on this object. The clock waits until it leaves the pad.
    virtual bool startsRun() const
    {
        return false;
    }
};

// Counts the time that the ball stays on the site without a break.
class CaptureBehavior : public ObjectBehavior
{
  public:
    explicit CaptureBehavior(float seconds);
    void onSiteStay(RunControl& run, unsigned ticks) const override;
    void onSiteLeave(RunControl& run) const override;

  protected:
    // An object that has nothing to capture now does not count.
    virtual bool armed(const RunControl&) const
    {
        return true;
    }
    // Once, on the last step of the time.
    virtual void onCaptured(RunControl& run) const = 0;

  private:
    unsigned ticks_;
};

// The ball starts here and returns here until it captures a checkpoint.
std::shared_ptr<const ObjectBehavior> startBehavior();
// A lost ball returns here after it has stayed for this long.
std::shared_ptr<const ObjectBehavior> checkpointBehavior(float seconds);
// Ends the run after the ball has stayed for this long.
std::shared_ptr<const ObjectBehavior> finishBehavior(float seconds);
} // namespace vt

#pragma once

#include <memory>

namespace vt
{
// The current run as one object sees it. The simulation implements it for each object in turn.
class RunControl
{
  public:
    virtual bool ballOnFloor() const = 0;
    virtual float ballSpeed() const = 0; // Metres per second.
    // Whether a lost ball returns to this object.
    virtual bool respawnsHere() const = 0;

    // Select the centre of the object if a sphere can safely respawn there.
    virtual bool respawnHere() = 0;
    // Remembers that the object was visited and reports it.
    virtual void captureCheckpoint() = 0;
    // Stops the ball and the clock.
    virtual void finish() = 0;

    // Whether the object wants to hear of every tick from now on, this one included.
    virtual void listenToTicks(bool listen) = 0;
    // A number that the object keeps for itself during the run. It starts at zero.
    virtual unsigned& counter() = 0;
    // How far the object is with what it does, from 0 to 1. The drawing reads it in every frame.
    virtual void showProgress(float share) = 0;

  protected:
    ~RunControl() = default;
};

// What an object does in a run. These are the events that it cannot work out from the others. They carry
// no data: what an object needs to know it asks the run. By default it ignores all of them.
// Objects share a behaviour and it never changes: everything that belongs to a run is kept there.
class ObjectBehavior
{
  public:
    virtual ~ObjectBehavior() = default;
    // The run starts. The ball is not on the board yet.
    virtual void onRunStart(RunControl&) const {}
    // The ball has come to the site of the object, rolling or in the air.
    virtual void onEnter(RunControl&) const {}
    // It has left the site, also because it is lost.
    virtual void onLeave(RunControl&) const {}
    // A step of the simulation has passed. Only for an object that listens, after the other events of the
    // step.
    virtual void onTick(RunControl&) const {}
    // Whether the ball starts on this object. The clock waits until it leaves the pad.
    virtual bool startsRun() const
    {
        return false;
    }
};

// Counts the time that the ball rolls on the site without a break.
class CaptureBehavior : public ObjectBehavior
{
  public:
    explicit CaptureBehavior(float seconds);
    void onEnter(RunControl& run) const override;
    void onLeave(RunControl& run) const override;
    void onTick(RunControl& run) const override;

  protected:
    // Asked on every step. A single no starts the time anew.
    virtual bool canCapture(const RunControl&) const
    {
        return true;
    }
    // When the time is over, and again only after a break.
    virtual void onCaptured(RunControl& run) const = 0;

  private:
    unsigned ticks_;
};

// The ball starts here and returns here until it captures a checkpoint.
std::shared_ptr<const ObjectBehavior> startBehavior();
// A lost ball returns here after it has stayed for this long.
std::shared_ptr<const ObjectBehavior> checkpointBehavior(float seconds);
// Ends the run after the ball has stayed for this long and was never faster than this, in metres per second.
std::shared_ptr<const ObjectBehavior> finishBehavior(float seconds, float maxSpeed);
} // namespace vt

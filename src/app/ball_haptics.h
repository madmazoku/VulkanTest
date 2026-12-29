#pragma once

#include "input/input_frame.h"
#include "play/world_frame.h"
#include <SDL3/SDL.h>
#include <memory>
#include <optional>

namespace vt
{

class HapticOutput;

// Owns feedback output only. Input strategies retain exclusive ownership of their controller handles.
class BallHaptics
{
  public:
    BallHaptics();
    ~BallHaptics();
    BallHaptics(const BallHaptics&) = delete;
    BallHaptics& operator=(const BallHaptics&) = delete;

    void update(const InputFrame& input, const WorldFrame& world, const SurfaceMaterials& materials,
                float impactImpulse, Uint64 nowMs);
    void stop();

  private:
    bool pulse(float low, float high, Uint32 durationMs, Uint64 nowMs);
    void silence();
    void playImpact(float strength, Uint64 nowMs);
    bool pausesAfterImpact(Uint64 nowMs);
    void playRolling(const std::optional<FloorContact>& contact, const SurfaceMaterials& materials,
                     Uint64 nowMs);
    std::optional<InputSelection> target_;
    std::unique_ptr<HapticOutput> output_;
    Uint64 retryAfter_ = 0;  // Both impacts and rolling wait after a rejected command.
    Uint64 nextPulse_ = 0;   // Rolling stays silent until then.
    Uint64 impactUntil_ = 0; // Zero once the pause after the last impact is over.
    float impactStrength_ = 0;
    bool playing_ = false;
};

} // namespace vt

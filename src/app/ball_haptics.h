#pragma once

#include "input/input_frame.h"
#include "play/world_frame.h"
#include <SDL3/SDL.h>
#include <optional>

namespace vt
{

// Owns feedback output only. Input strategies retain exclusive ownership of their controller handles.
class BallHaptics
{
  public:
    BallHaptics() = default;
    ~BallHaptics();
    BallHaptics(const BallHaptics&) = delete;
    BallHaptics& operator=(const BallHaptics&) = delete;

    void update(const InputFrame& input, const WorldFrame& world, const SurfaceMaterials& materials,
                float impactImpulse, Uint64 nowMs);
    void stop();

  private:
    // False when the device refused.
    bool pulse(float low, float high, Uint32 durationMs);
    void silence();
    void playImpact(float strength, Uint64 nowMs);
    bool pausesAfterImpact(Uint64 nowMs);
    void playRolling(const std::optional<FloorContact>& contact, const SurfaceMaterials& materials,
                     Uint64 nowMs);
#ifdef __ANDROID__
    SDL_Haptic* phoneVibrator();
    SDL_Haptic* phone_ = nullptr;
    bool triedPhone_ = false;
    bool initializedHaptics_ = false;
#endif
    std::optional<InputSelection> target_;
    Uint64 nextPulse_ = 0;   // Rolling stays silent until then.
    Uint64 impactUntil_ = 0; // Zero once the pause after the last impact is over.
    float impactStrength_ = 0;
    bool playing_ = false;
};

} // namespace vt

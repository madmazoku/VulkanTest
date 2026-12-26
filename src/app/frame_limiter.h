#pragma once

#include <SDL3/SDL_timer.h>

namespace vt
{
// Spaces presented frames evenly.
class FrameLimiter
{
  public:
    // Zero means no limit.
    explicit FrameLimiter(unsigned framesPerSecond)
        : intervalNs_(framesPerSecond ? SDL_NS_PER_SECOND / framesPerSecond : 0)
    {
    }

    void wait()
    {
        if (!intervalNs_)
            return;
        const Uint64 now = SDL_GetTicksNS();
        if (nextFrameNs_ == 0 || now >= nextFrameNs_)
            nextFrameNs_ = now + intervalNs_;
        else
        {
            SDL_DelayNS(nextFrameNs_ - now);
            nextFrameNs_ += intervalNs_;
        }
    }
    void reset()
    {
        nextFrameNs_ = 0;
    }

  private:
    Uint64 intervalNs_;
    Uint64 nextFrameNs_ = 0;
};
} // namespace vt

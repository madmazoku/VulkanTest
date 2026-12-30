#pragma once

#include "app/check_scenes.h"
#include <cstdint>
#include <string>

namespace vt
{
// Plays the scenes of --renderer-checks. Every scene depends only on the frame number.
class RendererChecks
{
  public:
    explicit RendererChecks(std::string captureDirectory);

    std::uint32_t minimumImages() const;
    void simulate(GameSession& session) const;
    void pose(WorldFrame& visible, BoardView& view, const GameSession& session) const;
    void advanceFog(FogClock& fog) const;
    bool dropsSight() const;
    std::string capturePath() const; // Empty when this frame is not saved.

    bool retrying() const
    {
        return retries_ != 0;
    }
    bool retryAfterRebuild();
    void countLoadingFrame();
    // Interrupts the first starts of the renderer while a worker still compiles the shaders.
    RendererChange interruptStart();
    // Moves to the next frame and prepares its board. The caller changes the renderer as asked.
    RendererChange finishFrame(GameSession& session, BoardLoader& loader, SDL_Window* window);
    bool finished() const;
    std::string frameName() const; // For messages: the number and the scene.

  private:
    void writeCaptureManifest(bool complete) const;
    std::string captureDirectory_;
    unsigned frame_ = 0;
    unsigned retries_ = 0;
    unsigned interruptedStarts_ = 0;
    std::uint64_t loadStartNs_ = 0; // Zero unless the board load is being measured.
    unsigned loadingFrames_ = 0;
};
} // namespace vt

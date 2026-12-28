#pragma once

#include "app/game_session.h"
#include "view/camera.h"
#include <cstdint>
#include <string>

struct SDL_Window;

namespace vt
{
// Holds the ball over the point and shows the markers in the middle of a capture.
void poseMarkerPreview(WorldFrame& visible, const GameSession& session, glm::vec2 point = {0, 0});

// The scripted scenes of --renderer-checks. Every scene depends only on the frame number.
class RendererChecks
{
  public:
    enum class Lifecycle
    {
        Keep,
        Suspend, // Release the window surface.
        Shutdown // Release the device.
    };

    explicit RendererChecks(std::string captureDirectory);

    std::uint32_t minimumImages() const;
    void simulate(GameSession& session);
    void poseMarkers(WorldFrame& visible, const GameSession& session) const;
    void poseScene(WorldFrame& visible, BoardView& view, const LevelDefinition& level) const;
    void advanceFog(FogClock& fog) const;
    bool dropsSight() const;
    std::string capturePath() const; // Empty when this frame is not saved.

    void countLoadingFrame();
    // Moves to the next frame and prepares its board. The caller changes the renderer as asked.
    Lifecycle finishFrame(GameSession& session, BoardLoader& loader, SDL_Window* window);
    bool finished() const;
    unsigned frameNumber() const
    {
        return frame_;
    }

  private:
    void writeCaptureManifest(bool complete) const;
    std::string captureDirectory_;
    unsigned frame_ = 0;
    std::uint64_t loadStartNs_ = 0; // Zero unless the board load is being measured.
    unsigned loadingFrames_ = 0;
};
} // namespace vt

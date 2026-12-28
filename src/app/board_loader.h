#pragma once

#include "play/simulation.h"
#include "view/board_drawing.h"
#include "view/visibility.h"
#include <cstdint>
#include <future>
#include <optional>

namespace vt
{
// The immutable drawing and the visibility cache are always built from one mesh.
class BoardPresentation
{
  public:
    explicit BoardPresentation(std::shared_ptr<const BoardMesh> mesh, bool wallsBlockView = true);
    const BoardDrawing& drawing() const
    {
        return drawing_;
    }
    VisibilityFrame look(glm::vec2 origin, FogClock clock)
    {
        return visibility_.update(origin, clock);
    }

  private:
    BoardDrawing drawing_;
    VisibilitySystem visibility_;
};

struct LoadedBoard
{
    BoardSimulation simulation;
    std::optional<BoardPresentation> presentation; // Empty when the mesh did not change.
};

// Builds a board on a worker thread. The worker owns its copy of the simulation, so Vulkan,
// ImGui and the active run stay on the main thread.
class BoardLoader
{
  public:
    // Without a seed the current layout is kept and only the physics changes.
    // The previous result must have been taken before starting another request.
    void start(BoardSimulation current, const PhysicsSettings& settings,
               std::optional<std::uint32_t> seed = {});
    // True from start() until take().
    bool loading() const
    {
        return pending_.valid();
    }
    bool ready() const;
    // Rethrows the error of a failed build.
    LoadedBoard take();

  private:
    std::future<LoadedBoard> pending_;
};
} // namespace vt

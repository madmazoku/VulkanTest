#pragma once

#include "play/simulation.h"
#include "view/visual_geometry.h"
#include <cstdint>
#include <future>
#include <optional>

namespace vt
{
struct LoadedBoard
{
    BoardSimulation simulation;
    std::optional<BoardDrawing> drawing; // Empty when the mesh did not change.
};

// Builds a board on a worker thread. The worker owns its copy of the simulation, so Vulkan,
// ImGui and the active run stay on the main thread.
class BoardLoader
{
  public:
    // Without a seed the current layout is kept and only the physics changes.
    void start(BoardSimulation current, const BoardPhysicsSettings& settings,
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

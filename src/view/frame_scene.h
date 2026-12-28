#pragma once

#include "view/camera.h"
#include "view/visibility.h"
#include "view/visual_geometry.h"

namespace vt
{
// Everything that decides how one frame looks. Only refers to its parts, so use it within one call.
struct FrameScene
{
    const LevelDefinition& level;
    const BoardDrawing& drawing;
    const WorldFrame& world; // What to show: an interpolated or posed state, not necessarily the last step.
    const BoardView& view;
    VisibilityFrame sight;
    std::uint64_t attempt = 0;
};
} // namespace vt

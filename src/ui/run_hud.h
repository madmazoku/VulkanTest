#pragma once

#include "ui/menu_data.h"

namespace vt
{
// Time, losses and checkpoints of the run.
void drawRunHud(const WorldFrame& world, std::size_t checkpointCount, std::size_t visitedCheckpoints);
// Frame rate and physical quantities over the field.
void drawMeasurements(const StatusView& view);
// What the player should do next, or how the run ended.
void drawGoalHint(const StatusView& view);
} // namespace vt

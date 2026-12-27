#pragma once

#include "ui/menu_data.h"

namespace vt
{
struct VisibilityFrame;

// The page under the open menu: key bindings, the current input and raw sensor data.
// It is drawn after input is polled, so it must stay non-interactive.
void drawInputDiagnostics(const StatusView& view);
// The polygon in sight, over the field and behind the interface.
void drawVisibilityOutline(const VisibilityFrame& frame, const BoardCamera& camera, float scale);
} // namespace vt

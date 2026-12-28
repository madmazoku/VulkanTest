#pragma once

#include "ui/menu_data.h"

namespace vt
{
// The page under the open menu: key bindings, the current input and raw sensor data.
// It is drawn after input is polled, so it must stay non-interactive.
void drawInputDiagnostics(const StatusView& view);
} // namespace vt

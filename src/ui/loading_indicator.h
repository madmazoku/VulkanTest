#pragma once

#include "imgui.h"
#include <optional>

namespace vt
{
// A spinner with a label in the middle of the window. The progress from 0 to 1 adds a bar below them.
void drawLoadingIndicator(ImVec2 center, float scale, const char* label, std::optional<float> progress = {});
} // namespace vt

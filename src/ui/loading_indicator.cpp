#include "ui/loading_indicator.h"
#include <cmath>

namespace vt
{
void drawLoadingIndicator(ImVec2 center, float scale)
{
    auto* draw = ImGui::GetForegroundDrawList();
    const char* label = "Generating maze...";
    const auto size = ImGui::CalcTextSize(label);
    const float radius = 11 * scale;
    draw->AddRectFilled({center.x - size.x * .5f - 18 * scale, center.y - 31 * scale},
                        {center.x + size.x * .5f + 18 * scale, center.y + size.y + 15 * scale},
                        IM_COL32(16, 24, 37, 245), 8 * scale);
    const float angle = float(std::fmod(ImGui::GetTime() * 4.5, 6.283185));
    draw->PathArcTo({center.x, center.y - 11 * scale}, radius, angle, angle + 4.7f, 24);
    draw->PathStroke(IM_COL32(182, 218, 244, 255), 0, 2.5f * scale);
    draw->AddText({center.x - size.x * .5f, center.y + 5 * scale}, IM_COL32_WHITE, label);
}
} // namespace vt

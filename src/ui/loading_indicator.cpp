#include "ui/loading_indicator.h"
#include <algorithm>
#include <cmath>

namespace vt
{
void drawLoadingIndicator(ImVec2 center, float scale, const char* label, std::optional<float> progress)
{
    auto* draw = ImGui::GetForegroundDrawList();
    const auto size = ImGui::CalcTextSize(label);
    const float radius = 11 * scale;
    const float left = center.x - size.x * .5f, right = center.x + size.x * .5f;
    const float bottom = center.y + size.y + (progress ? 25 : 15) * scale;
    draw->AddRectFilled({left - 18 * scale, center.y - 31 * scale}, {right + 18 * scale, bottom},
                        IM_COL32(16, 24, 37, 245), 8 * scale);
    const float angle = float(std::fmod(ImGui::GetTime() * 4.5, 6.283185));
    draw->PathArcTo({center.x, center.y - 11 * scale}, radius, angle, angle + 4.7f, 24);
    draw->PathStroke(IM_COL32(182, 218, 244, 255), 0, 2.5f * scale);
    draw->AddText({left, center.y + 5 * scale}, IM_COL32_WHITE, label);
    if (progress)
    {
        const float top = center.y + size.y + 12 * scale, height = 4 * scale;
        const float filled = left + (right - left) * std::clamp(*progress, 0.f, 1.f);
        draw->AddRectFilled({left, top}, {right, top + height}, IM_COL32(48, 62, 84, 255));
        draw->AddRectFilled({left, top}, {filled, top + height}, IM_COL32(182, 218, 244, 255));
    }
}
} // namespace vt

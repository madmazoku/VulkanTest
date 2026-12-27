#include "ui/menu_widgets.h"
#include "imgui.h"
#include <algorithm>

namespace vt
{
bool MenuWidgets::button(const char* label)
{
    const bool pressed = ImGui::Button(label, {0, 36 * scale_});
    noteUse();
    return pressed;
}

bool MenuWidgets::checkbox(const char* label, bool& value)
{
    const bool changed = ImGui::Checkbox(label, &value);
    noteUse();
    return changed;
}

void MenuWidgets::limitWidth(float share, float maximum) const
{
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * share, maximum * scale_));
}

void MenuWidgets::continueRowIfWider(float width) const
{
    if (ImGui::GetContentRegionAvail().x >= width * scale_)
        ImGui::SameLine();
}

void MenuWidgets::noteUse()
{
    use_.hovered |= ImGui::IsItemHovered();
    use_.active |= ImGui::IsItemActive();
}
} // namespace vt

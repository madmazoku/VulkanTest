#include "ui/menu_widgets.h"
#include "imgui.h"
#include <algorithm>

namespace vt
{
bool MenuWidgets::button(const char* label)
{
    const bool pressed = ImGui::Button(label, {0, 36 * scale_});
    noteHover();
    return pressed;
}

bool MenuWidgets::checkbox(const char* label, bool& value)
{
    const bool changed = ImGui::Checkbox(label, &value);
    noteHover();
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

void MenuWidgets::noteHover()
{
    hovered_ |= ImGui::IsItemHovered();
}
} // namespace vt

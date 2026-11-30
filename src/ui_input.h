#pragma once
#include "imgui.h"
#include "input/input_frame.h"

namespace vt
{
enum class RightDragOwner
{
    None,
    Ui,
    Input
};

// Evaluate after controls have been built, before polling input and drawing its diagnostics.
inline InputContext uiInputContext(bool focused, RightDragOwner& dragOwner, bool controlsHovered)
{
    const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool captured = controlsHovered || ImGui::IsAnyItemActive() || popup;
    if (!focused)
        dragOwner = RightDragOwner::None;
    else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        dragOwner = captured ? RightDragOwner::Ui : RightDragOwner::Input;
    if (popup && ImGui::IsMouseDown(ImGuiMouseButton_Right))
        dragOwner = RightDragOwner::Ui;
    const InputContext context{ImGui::GetIO().WantCaptureKeyboard,
                               captured || dragOwner == RightDragOwner::Ui, focused,
                               focused && dragOwner == RightDragOwner::Input};
    // Keep the input owner's final motion on the release frame, then release ownership.
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
        dragOwner = RightDragOwner::None;
    return context;
}
} // namespace vt

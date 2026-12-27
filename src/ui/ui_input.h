#pragma once
#include "imgui.h"
#include "input/input_frame.h"
#include "ui/menu_widgets.h"

namespace vt
{
enum class RightDragOwner
{
    None,
    Ui,
    Input
};

// Evaluate after controls have been built, before polling input and drawing its diagnostics.
// The controls window covers the field, and ImGui treats a press on its empty background as an active
// item that wants the keyboard. Only a widget may take input from the game.
inline InputContext uiInputContext(bool focused, RightDragOwner& dragOwner, const ControlsUse& controls)
{
    const bool popup = ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup);
    const bool captured = controls.hovered || controls.active || popup;
    if (!focused)
        dragOwner = RightDragOwner::None;
    else if (ImGui::IsMouseClicked(ImGuiMouseButton_Right))
        dragOwner = captured ? RightDragOwner::Ui : RightDragOwner::Input;
    if (popup && ImGui::IsMouseDown(ImGuiMouseButton_Right))
        dragOwner = RightDragOwner::Ui;
    const InputContext context{controls.active || ImGui::GetIO().WantTextInput,
                               captured || dragOwner == RightDragOwner::Ui, focused,
                               focused && dragOwner == RightDragOwner::Input};
    // Keep the input owner's final motion on the release frame, then release ownership.
    if (!ImGui::IsMouseDown(ImGuiMouseButton_Right))
        dragOwner = RightDragOwner::None;
    return context;
}
} // namespace vt

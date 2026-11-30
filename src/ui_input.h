#pragma once
#include "imgui.h"
#include "input/input_frame.h"

namespace vt
{
// Evaluate after constructing this frame's UI. The full-screen background is not a mouse consumer.
inline InputContext uiInputContext(bool focused)
{
    return {ImGui::GetIO().WantCaptureKeyboard,
            ImGui::IsAnyItemHovered() || ImGui::IsAnyItemActive() ||
                ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup),
            focused};
}
} // namespace vt

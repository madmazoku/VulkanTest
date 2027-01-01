#include "ui/game_menu.h"
#include "imgui.h"
#include "ui/diagnostics.h"
#include "ui/menu_widgets.h"
#include "ui/run_hud.h"
#include <algorithm>

namespace vt
{
void GameMenu::close()
{
    open_ = false;
    touchScroll_ = false;
    adjustingPicture_ = false;
    loadError_.clear();
    controlsPanel_.reportSelection(true);
    physicsPanel_.discardDraft();
}

void GameMenu::scrollByTouch()
{
    const auto& io = ImGui::GetIO();
    if (!open_ || io.MouseSource != ImGuiMouseSource_TouchScreen ||
        !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        touchScroll_ = false;
        return;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        touchScroll_ = ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive();
    if (touchScroll_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
}

const GameMenu::HudButton* GameMenu::hudButtonAt(glm::vec2 point) const
{
    const auto button =
        std::find_if(hudButtons_.begin(), hudButtons_.end(),
                     [point](const HudButton& shown)
                     {
                         const auto& r = shown.bounds;
                         return point.x >= r.x && point.x < r.z && point.y >= r.y && point.y < r.w;
                     });
    return button != hudButtons_.end() ? &*button : nullptr;
}

bool GameMenu::touchOnField(glm::vec2 point) const
{
    return !open_ && !hudButtons_.empty() && !hudButtonAt(point);
}

void GameMenu::pressByTouch(glm::vec2 point)
{
    if (const auto* button = hudButtonAt(point); button && !open_)
        touched_.push_back(button->id);
}

// While the menu is closed, a touch outside these buttons goes to the field.
bool GameMenu::hudButton(MenuWidgets& widgets, HudButtonId id, const char* label, PressOn press)
{
    const bool released = widgets.button(label);
    const bool clicked = press == PressOn::Down ? ImGui::IsItemActivated() : released;
    if (!open_)
    {
        const auto low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
        hudButtons_.push_back({id, {low.x, low.y, high.x, high.y}});
    }
    return clicked || std::find(touched_.begin(), touched_.end(), id) != touched_.end();
}

void GameMenu::drawButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands)
{
    commands.toggle = hudButton(widgets, HudButtonId::Menu, open_ ? "Resume" : "Menu");
    ImGui::SameLine();
    commands.calibrate = hudButton(widgets, HudButtonId::Neutral, "Neutral");
    if (open_)
        return;
    if (view.finished)
    {
        widgets.continueRowIfWider(150);
        if (hudButton(widgets, HudButtonId::NextLayout, "Next layout"))
            commands.board = NewLayout{};
    }
    else if (view.hasTouch)
    {
        widgets.continueRowIfWider(75);
        commands.hop = hudButton(widgets, HudButtonId::Hop, "Hop", PressOn::Down);
    }
}

void GameMenu::drawLoadError() const
{
    if (loadError_.empty())
        return;
    ImGui::PushStyleColor(ImGuiCol_Text, {1, .61f, .46f, 1});
    ImGui::TextWrapped("Could not build the board: %s", loadError_.c_str());
    ImGui::PopStyleColor();
}

void GameMenu::drawLevelButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands)
{
    ImGui::SeparatorText("Level");
    if (view.seed)
        ImGui::Text("Seed %u", *view.seed);
    if (widgets.button("Restart"))
        commands.board = Restart{};
    ImGui::SameLine();
    if (widgets.button("New layout"))
        commands.board = NewLayout{};
}

MenuCommands GameMenu::controls(const ControlsView& view)
{
    if (ImGui::IsKeyPressed(ImGuiKey_F3, false))
        settings_.wireframe = !settings_.wireframe;

    MenuCommands commands;
    MenuWidgets widgets(view.scale);
    hudButtons_.clear();
    drawButtons(widgets, view, commands);
    touched_.clear();
    drawLoadError();
    if (open_)
    {
        controlsPanel_.draw(widgets, view, settings_, commands);
        drawLevelButtons(widgets, view, commands);
        adjustingPicture_ = drawVisualizationPanel(widgets, settings_, view.hasTouch);
        physicsPanel_.draw(widgets, view, settings_, commands);
    }
    commands.controls = widgets.use();
    return commands;
}

void GameMenu::status(const StatusView& view) const
{
    drawRunHud(view.world, view.checkpointCount, view.visitedCheckpoints);
    if (open_)
    {
        drawInputDiagnostics(view);
        return;
    }
    if (settings_.showMeasurements)
        drawMeasurements(view);
    else if (view.posed)
    {
        ImGui::TextDisabled("Marker preview");
        return;
    }
    drawGoalHint(view);
}
} // namespace vt

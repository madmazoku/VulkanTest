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
    adjustingSky_ = false;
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

bool GameMenu::touchOnField(glm::vec2 point) const
{
    return !open_ && !hudButtons_.empty() &&
           std::none_of(hudButtons_.begin(), hudButtons_.end(), [point](glm::vec4 r)
                        { return point.x >= r.x && point.x < r.z && point.y >= r.y && point.y < r.w; });
}

// While the menu is closed, a touch outside these buttons goes to the field.
bool GameMenu::hudButton(MenuWidgets& widgets, const char* label)
{
    const bool pressed = widgets.button(label);
    if (!open_)
    {
        const auto low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
        hudButtons_.emplace_back(low.x, low.y, high.x, high.y);
    }
    return pressed;
}

void GameMenu::drawButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands)
{
    commands.toggle = hudButton(widgets, open_ ? "Resume" : "Menu");
    ImGui::SameLine();
    commands.calibrate = hudButton(widgets, "Neutral");
    if (open_)
        return;
    if (view.finished)
    {
        widgets.continueRowIfWider(150);
        if (hudButton(widgets, "Next layout"))
            commands.board = NewLayout{};
    }
    else if (view.hasTouch)
    {
        widgets.continueRowIfWider(75);
        commands.hop = hudButton(widgets, "Hop");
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
    drawLoadError();
    if (open_)
    {
        controlsPanel_.draw(widgets, view, settings_, commands);
        drawLevelButtons(widgets, view, commands);
        adjustingSky_ = drawVisualizationPanel(widgets, settings_, view.hasTouch);
        physicsPanel_.draw(widgets, view, settings_, commands);
    }
    commands.controls = widgets.use();
    return commands;
}

void GameMenu::status(const StatusView& view) const
{
    drawRunHud(view.world, view.checkpointCount);
    if (open_)
    {
        drawInputDiagnostics(view);
        return;
    }
    if (settings_.showMeasurements)
        drawMeasurements(view);
    else if (view.markerPreview)
    {
        ImGui::TextDisabled("Marker preview");
        return;
    }
    drawGoalHint(view);
}
} // namespace vt

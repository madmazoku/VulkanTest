#pragma once

#include "ui/menu_data.h"
#include "ui/physics_panel.h"
#include "ui/settings_panel.h"
#include <string>
#include <vector>

namespace vt
{
// The controls window: gameplay buttons and the HUD, or the open menu with its panels.
class GameMenu
{
  public:
    explicit GameMenu(const MenuSettings& settings) : settings_(settings) {}
    const MenuSettings& settings() const
    {
        return settings_;
    }

    // Draw the interactive part before polling input and the status after it, in one window.
    MenuCommands controls(const ControlsView& view);
    void status(const StatusView& view) const;
    void scrollByTouch();

    bool open() const
    {
        return open_;
    }
    void toggle()
    {
        if (open_)
            close();
        else
            open_ = true;
    }
    void close();
    // The sky slider is being dragged, so the backdrop should show through the menu.
    bool adjustingSky() const
    {
        return adjustingSky_;
    }
    bool touchOnField(glm::vec2 point) const;

    void devicesChanged()
    {
        controlsPanel_.devicesChanged();
    }
    void reportSelection(bool succeeded)
    {
        controlsPanel_.reportSelection(succeeded);
    }
    // Shown under the buttons, with the menu open or closed, until the menu closes.
    void reportLoadError(const char* message)
    {
        loadError_ = message;
    }

  private:
    bool hudButton(MenuWidgets& widgets, const char* label);
    void drawButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands);
    void drawLoadError() const;
    void drawLevelButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands);

    MenuSettings settings_;
    ControlsPanel controlsPanel_;
    PhysicsPanel physicsPanel_;
    bool open_ = false;
    bool touchScroll_ = false;
    bool adjustingSky_ = false;
    std::string loadError_;
    // Bounds of the last displayed gameplay buttons, in window coordinates.
    std::vector<glm::vec4> hudButtons_;
};
} // namespace vt

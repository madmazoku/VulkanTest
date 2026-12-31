#pragma once

#include "ui/menu_data.h"
#include "ui/physics_panel.h"
#include "ui/settings_panel.h"
#include <string>
#include <string_view>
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
    // The slider of the sky or the ball is being dragged, so the picture should show through the menu.
    bool adjustingPicture() const
    {
        return adjustingPicture_;
    }
    bool touchOnField(glm::vec2 point) const;
    // SDL turns only the first finger into a mouse. This presses the button under any of them,
    // in the next controls(). Does nothing while the menu is open.
    void pressByTouch(glm::vec2 point);
    void forgetTouches()
    {
        touched_.clear();
    }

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
    enum class PressOn
    {
        Release, // For mouse clicks: the player can still slide off. Touch always fires on press.
        Down     // At once, for actions of the ball.
    };
    enum class HudButtonId
    {
        Menu,
        Neutral,
        Hop,
        NextLayout
    };
    struct HudButton
    {
        HudButtonId id;
        glm::vec4 bounds; // In window coordinates.
    };

    bool hudButton(MenuWidgets& widgets, HudButtonId id, const char* label, PressOn press = PressOn::Release);
    const HudButton* hudButtonAt(glm::vec2 point) const;
    void drawButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands);
    void drawLoadError() const;
    void drawLevelButtons(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands);

    MenuSettings settings_;
    ControlsPanel controlsPanel_;
    PhysicsPanel physicsPanel_;
    bool open_ = false;
    bool touchScroll_ = false;
    bool adjustingPicture_ = false;
    std::string loadError_;
    std::vector<HudButton> hudButtons_; // The gameplay buttons shown last.
    std::vector<HudButtonId> touched_;
};
} // namespace vt

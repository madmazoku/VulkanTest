#pragma once

#include "ui/menu_data.h"
#include <vector>

namespace vt
{
class MenuWidgets;

// Input source, tilt, camera and vibration.
class ControlsPanel
{
  public:
    void draw(MenuWidgets& widgets, const ControlsView& view, MenuSettings& settings, MenuCommands& commands);
    void devicesChanged()
    {
        refreshSources_ = true;
        selectionFailed_ = false;
    }
    void reportSelection(bool succeeded)
    {
        selectionFailed_ = !succeeded;
    }

  private:
    void drawSources(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands);

    std::vector<InputOption> sources_;
    bool refreshSources_ = false;
    bool selectionFailed_ = false;
};

// Fog, sky, the ball and diagnostic layers of the picture. Returns whether the slider of the sky or the
// ball is being dragged.
bool drawVisualizationPanel(MenuWidgets& widgets, MenuSettings& settings, bool hasTouch);
} // namespace vt

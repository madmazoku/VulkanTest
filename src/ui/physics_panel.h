#pragma once

#include "ui/menu_data.h"
#include <optional>

namespace vt
{
class MenuWidgets;

// Edits a draft of the physics settings. Applying it restarts the run.
class PhysicsPanel
{
  public:
    void draw(MenuWidgets& widgets, const ControlsView& view, MenuSettings& settings, MenuCommands& commands);
    // Forget the edits that were not applied.
    void discardDraft()
    {
        draft_.reset();
    }

  private:
    int material_ = 0; // The ball, then the surfaces in BoardMaterial order.
    std::optional<PhysicsSettings> draft_;
};
} // namespace vt

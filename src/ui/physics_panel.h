#pragma once

#include "ui/menu_data.h"
#include <string>

namespace vt
{
class MenuWidgets;

// Edits a draft of the physics settings. Applying it restarts the run.
class PhysicsPanel
{
  public:
    void draw(MenuWidgets& widgets, const ControlsView& view, MenuSettings& settings, MenuCommands& commands);
    void reportError(const char* message)
    {
        error_ = message;
    }
    // Forget the edits that were not applied.
    void discardDraft()
    {
        draft_.reset();
        error_.clear();
    }

  private:
    int material_ = 0; // The ball, then the surfaces in BoardMaterial order.
    std::optional<PhysicsSettings> draft_;
    std::string error_;
};
} // namespace vt

#pragma once

namespace vt
{
// How the player is using the widgets right now.
struct ControlsUse
{
    bool hovered = false;
    bool active = false; // Pressed, dragged or edited, even if the pointer has left the widget.
};

// Widgets of the menu at the interface scale. Remembers whether any of them is in use.
class MenuWidgets
{
  public:
    explicit MenuWidgets(float scale) : scale_(scale) {}

    // Tall enough for a finger.
    bool button(const char* label);
    bool checkbox(const char* label, bool& value);
    // The next widget takes a share of the free width, up to a maximum in unscaled pixels.
    void limitWidth(float share, float maximum) const;
    // Continue the row while the free width is enough, in unscaled pixels.
    void continueRowIfWider(float width) const;

    // Call after drawing any other widget.
    void noteUse();
    void captureMouse()
    {
        use_.hovered = true;
    }
    const ControlsUse& use() const
    {
        return use_;
    }

  private:
    float scale_;
    ControlsUse use_;
};
} // namespace vt

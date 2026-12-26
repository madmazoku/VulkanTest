#pragma once

namespace vt
{
// Widgets of the menu at the interface scale. Remembers whether the pointer is over any of them.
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
    void noteHover();
    void captureMouse()
    {
        hovered_ = true;
    }
    bool hovered() const
    {
        return hovered_;
    }

  private:
    float scale_;
    bool hovered_ = false;
};
} // namespace vt

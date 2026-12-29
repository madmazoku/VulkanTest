#pragma once

#include "input/pinch_zoom.h"
#include "view/camera.h"
#include <algorithm>

namespace vt
{
// How close the camera is, and the gesture of two fingers that changes it.
class BoardZoom
{
  public:
    float value() const
    {
        return value_;
    }
    void change(float delta)
    {
        value_ = std::clamp(value_ + delta, minBoardZoom, maxBoardZoom);
    }

    // Returns to the default for the viewport at the next fit(). Ends the gesture.
    void refit()
    {
        fitted_ = false;
        pinch_.reset();
    }
    // Does nothing after the first call with a visible viewport.
    void fit(float width, float height)
    {
        if (fitted_ || width <= 0 || height <= 0)
            return;
        value_ = defaultBoardZoom(width, height);
        fitted_ = true;
    }

    PinchZoom& pinch()
    {
        return pinch_;
    }
    void endPinch()
    {
        pinch_.reset();
    }
    // What the fingers have added since the last call.
    float takePinch()
    {
        return value_ * (pinch_.takeFactor() - 1);
    }

  private:
    float value_ = 1;
    bool fitted_ = false;
    PinchZoom pinch_;
};
} // namespace vt

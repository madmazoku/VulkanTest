#pragma once

#include "board_camera.h"
#include "input/input_frame.h"
#include <optional>
#include <vector>

namespace vt
{

struct MenuCommands
{
    std::optional<std::optional<InputSelection>> chooseSource;
    std::optional<float> maxAngleDegrees;
    bool calibrate = false;
    bool toggle = false;
    bool restart = false;
    bool newLayout = false;
    bool controlsHovered = false;
};

class GameMenu
{
  public:
    MenuCommands controls(float scale, std::optional<InputSelection> requested, float maxAngleDegrees,
                          GoalState goal);
    CameraChoice cameraChoice() const
    {
        return camera_;
    }
    bool touchOnField(glm::vec2 point) const;
    void devicesChanged()
    {
        refreshSources_ = true;
    }
    void status(const InputFrame& frame, const MotionDiagnostics& diagnostics, const WorldFrame& world,
                float scale, CameraMode camera, DisplayLocation display, bool hasTouch) const;
    bool open() const
    {
        return open_;
    }
    void toggle()
    {
        open_ = !open_;
    }
    void close()
    {
        open_ = false;
    }
    void reportSelection(bool succeeded)
    {
        selectionFailed_ = !succeeded;
    }

  private:
    bool open_ = false;
    bool selectionFailed_ = false;
    CameraChoice camera_ = CameraChoice::Auto;
    std::vector<InputOption> sources_;
    bool refreshSources_ = false;
    // Bounds of the last displayed gameplay buttons, in window coordinates.
    std::vector<glm::vec4> hudButtons_;
};

} // namespace vt

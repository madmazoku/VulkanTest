#pragma once

#include "board_camera.h"
#include "input/input_frame.h"
#include <optional>
#include <string>
#include <vector>

namespace vt
{

struct VisibilityFrame;
struct FrameStats;

void drawVisibilityOutline(const VisibilityFrame& frame, const BoardCamera& camera, float scale);

struct MenuCommands
{
    std::optional<std::optional<InputSelection>> chooseSource;
    std::optional<float> maxAngleDegrees;
    std::optional<BoardPhysicsSettings> restartWithPhysics;
    bool calibrate = false;
    bool hop = false;
    bool toggle = false;
    bool restart = false;
    bool newLayout = false;
    bool controlsHovered = false;
};

class GameMenu
{
  public:
    explicit GameMenu(bool showVisibility = false, bool showMeasurements = false, bool heatHaze = true,
                      bool wireframe = false);
    bool showMeasurements() const
    {
        return showMeasurements_;
    }
    bool showVisibility() const
    {
        return showVisibility_;
    }
    MenuCommands controls(float scale, std::optional<InputSelection> requested, float maxAngleDegrees,
                          GoalState goal, const BoardPhysicsSettings& physics,
                          const BoardPhysicsSettings& defaults, float appliedMaxSlope,
                          std::optional<std::uint32_t> seed, bool hasTouch);
    CameraChoice cameraChoice() const
    {
        return camera_;
    }
    bool vibrationEnabled() const
    {
        return vibrationEnabled_;
    }
    bool heatHaze() const
    {
        return heatHaze_;
    }
    bool wireframe() const
    {
        return wireframe_;
    }
    float skyBrightness() const
    {
        return skyPercent_ / 100.f;
    }
    bool adjustingSky() const
    {
        return adjustingSky_;
    }
    float forgetRate() const;
    bool touchOnField(glm::vec2 point) const;
    void scrollByTouch();
    void devicesChanged()
    {
        refreshSources_ = true;
        selectionFailed_ = false;
    }
    void status(const InputFrame& frame, const MotionDiagnostics& diagnostics, const WorldFrame& world,
                const LevelDefinition& level, CameraMode camera, DisplayLocation display, bool hasTouch,
                const FrameStats& stats, bool markerPreview) const;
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
    void close()
    {
        open_ = false;
        selectionFailed_ = false;
        touchScroll_ = false;
        adjustingSky_ = false;
        physicsDraft_.reset();
        physicsError_.clear();
    }
    void reportSelection(bool succeeded)
    {
        selectionFailed_ = !succeeded;
    }

    void reportPhysicsError(const char* message)
    {
        physicsError_ = message;
    }

  private:
    bool open_ = false;
    bool selectionFailed_ = false;
    bool touchScroll_ = false;
    CameraChoice camera_ = CameraChoice::Auto;
    std::vector<InputOption> sources_;
    bool refreshSources_ = false;
    int physicsMaterial_ = 0;
    bool vibrationEnabled_ = true;
    bool showMeasurements_;
    bool showVisibility_;
    bool heatHaze_;
    bool wireframe_;
    int forgetSpeed_;
    int skyPercent_ = 100;
    bool adjustingSky_ = false;
    std::optional<BoardPhysicsSettings> physicsDraft_;
    std::string physicsError_;
    // Bounds of the last displayed gameplay buttons, in window coordinates.
    std::vector<glm::vec4> hudButtons_;
};

} // namespace vt

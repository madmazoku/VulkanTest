#pragma once

#include "input/input_frame.h"
#include "level/level_definition.h"
#include "play/world_frame.h"
#include "ui/menu_widgets.h"
#include "view/camera.h"
#include <cstddef>
#include <cstdint>
#include <optional>
#include <variant>

namespace vt
{
struct FrameStats;

// What the player chose in the menu. The application reads these on every frame.
struct MenuSettings
{
    CameraChoice camera = CameraChoice::Auto;
    bool vibration = true;
    float forgetRate = 1.f / 3; // Half-lives of the fog memory per second of play.
    int skyPercent = 100;
    int goldPercent = 0; // Share of the ball that has turned from wood into gold.
    bool showMeasurements = false;
    bool wireframe = false;

    float skyBrightness() const
    {
        return skyPercent / 100.f;
    }
};

// An absent command keeps the current input, an empty selection chooses Auto.
struct ChooseSource
{
    std::optional<InputSelection> selection;
};

struct Restart
{
};
struct NewLayout
{
};
struct ApplyPhysics
{
    PhysicsSettings settings;
};
using BoardCommand = std::variant<std::monostate, Restart, NewLayout, ApplyPhysics>;

// What the application must do after the controls are drawn, and who owns the pointer.
struct MenuCommands
{
    std::optional<ChooseSource> chooseSource;
    std::optional<float> maxAngleDegrees;
    BoardCommand board;
    bool calibrate = false;
    bool hop = false;
    bool toggle = false;
    ControlsUse controls;
};

// State shown by the controls, before input is polled.
struct ControlsView
{
    float scale = 1; // Of the whole interface.
    std::optional<InputSelection> requestedSource;
    float maxAngleDegrees = 0;
    bool finished = false;
    PhysicsSettings physics, defaultPhysics;
    float appliedMaxSlope = 0; // Degrees.
    std::optional<std::uint32_t> seed;
    bool hasTouch = false;
};

// State shown by the HUD and diagnostics, after input is polled. Lives for one call.
struct StatusView
{
    const InputFrame& input;
    const MotionDiagnostics& diagnostics;
    const WorldFrame& world;
    const FrameStats& stats;
    std::size_t checkpointCount = 0, visitedCheckpoints = 0;
    bool ballInGoal = false; // It rolls on the pad of the goal.
    CameraMode camera{};
    DisplayLocation display{};
    bool hasTouch = false;
    bool posed = false; // The world is set up for a look, so hints for the player make no sense.
};
} // namespace vt

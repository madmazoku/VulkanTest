#pragma once

#include "board_world.h"

namespace vt
{
enum class CameraMode
{
    TiltBoard,
    BehindGlass
};
enum class CameraChoice
{
    Auto,
    TiltBoard,
    BehindGlass
};
enum class DisplayLocation
{
    Unknown,
    BuiltIn,
    External
};

struct BoardView
{
    CameraMode mode = CameraMode::TiltBoard;
    float zoom = 1;
    glm::vec2 viewingTilt{0}; // Calibrated device angles in radians. Positive = right/far edge down.
};

struct BoardCamera
{
    glm::mat4 board{1};
    glm::mat4 viewProjection{1};
    glm::vec3 eye{0};
};

float defaultBoardZoom(float width, float height);
CameraMode resolveCamera(CameraChoice choice, bool builtInMotion, DisplayLocation display);
BoardCamera makeBoardCamera(float aspect, const LevelDefinition& level, const WorldFrame& world,
                            BoardView view);
} // namespace vt

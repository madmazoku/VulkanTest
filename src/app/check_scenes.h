#pragma once

#include "app/budget_profile.h"
#include "app/game_session.h"
#include "view/camera.h"
#include <cstdint>
#include <span>

struct SDL_Window;

namespace vt
{
// Holds the ball over the point and shows the markers in the middle of a capture.
void poseMarkerPreview(WorldFrame& visible, const GameSession& session, glm::vec2 point = {0, 0});

// What the renderer goes through before a scene.
enum class RendererChange
{
    None,
    Suspend, // Release the window surface.
    Shutdown // Release the device.
};

// What a scene may change before its first frame.
struct SceneSetup
{
    GameSession& session;
    BoardLoader& loader;
    SDL_Window* window;
};

// One frame of a scene. The pose starts from the simulated world and the camera of the application.
struct SceneFrame
{
    unsigned index; // Within the scene.
    const GameSession& session;
    WorldFrame& visible;
    BoardView& view; // The time of lava and stars runs with the frames unless the pose holds it.
};

// By default the fog forgets at once, so every view stands alone.
struct FogStep
{
    double seconds = 0;
    bool instant = true;
    bool restart = false;
    bool dropSight = false; // Draw the frame without a sight polygon.
};

// Everything about one scene of --renderer-checks. Unset functions keep the default behaviour.
struct CheckScene
{
    const char* name;
    unsigned frames;
    void (*pose)(const SceneFrame& frame);
    RendererChange (*enter)(const SceneSetup& setup) = nullptr;
    StepEvents (*simulate)(GameSession& session, unsigned index) = nullptr;
    FogStep (*fog)(unsigned index) = nullptr;
    bool captureAll = false; // Otherwise only the frames with round numbers are saved.
    std::uint32_t minimumImages = 2;
};

// In the order of display.
std::span<const CheckScene> checkScenes();

// The loader may fall back to another seed. The scenes need exactly this one.
inline constexpr std::uint32_t checkMazeSeed = BudgetProfile::seed;
} // namespace vt

#pragma once

#include <string>

namespace vt
{
enum class LaunchMode
{
    Game,
    MarkerPreview, // The prototype board with the altars in the middle of a capture.
    SkyPreview,    // The sky alone.
    BudgetProfile, // The GPU time on a fixed route through a maze. Implies smoke.
    RendererChecks // The scripted scenes, which begin on the prototype board. Implies smoke.
};

struct LaunchOptions
{
    LaunchMode mode = LaunchMode::Game;
    bool smoke = false; // Exit by itself after a short run.
    bool showMeasurements = false;
    bool wireframe = false;
    std::string captureDirectory; // Renderer checks save their frames here unless empty.
    // The first option that is unknown, incomplete or at odds with the mode. The program must not start.
    std::string invalidArgument;
};

LaunchOptions parseLaunchOptions(int argc, char** argv);
} // namespace vt

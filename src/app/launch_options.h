#pragma once

#include <string>

namespace vt
{
struct LaunchOptions
{
    bool smoke = false;          // Exit by itself after a short run.
    bool rendererChecks = false; // Play the scripted scenes. Implies smoke and previewMarkers.
    bool previewMarkers = false;
    bool previewSky = false;
    bool showVisibility = false;
    bool showMeasurements = false;
    bool heatHaze = true;
    bool wireframe = false;
    std::string invalidArgument;  // The first unknown or incomplete option. The program must not start.
    std::string captureDirectory; // Renderer checks save their frames here unless empty.
};

LaunchOptions parseLaunchOptions(int argc, char** argv);
} // namespace vt

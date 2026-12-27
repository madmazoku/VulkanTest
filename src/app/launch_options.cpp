#include "app/launch_options.h"
#include <cstring>

namespace vt
{
LaunchOptions parseLaunchOptions(int argc, char** argv)
{
    LaunchOptions options;
    for (int i = 1; i < argc; ++i)
    {
        const auto is = [&](const char* name) { return std::strcmp(argv[i], name) == 0; };
        if (is("--smoke"))
            options.smoke = true;
        else if (is("--renderer-checks"))
            options.rendererChecks = true;
        else if (is("--show-visibility"))
            options.showVisibility = true;
        else if (is("--show-measurements"))
            options.showMeasurements = true;
        else if (is("--wireframe"))
            options.wireframe = true;
        else if (is("--no-heat-haze"))
            options.heatHaze = false;
        else if (is("--preview-sky"))
            options.previewSky = true;
        else if (is("--preview-markers"))
            options.previewMarkers = true;
        else if (is("--capture-frames") && i + 1 < argc && argv[i + 1][0] != '\0' &&
                 std::strncmp(argv[i + 1], "--", 2) != 0)
            options.captureDirectory = argv[++i];
        else if (options.invalidArgument.empty())
            options.invalidArgument = argv[i];
    }
    if (options.rendererChecks)
    {
        options.smoke = options.previewMarkers = true;
        options.previewSky = false;
    }
    return options;
}
} // namespace vt

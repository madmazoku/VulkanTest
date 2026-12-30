#include "app/launch_options.h"
#include <cstring>

namespace vt
{
LaunchOptions parseLaunchOptions(int argc, char** argv)
{
    LaunchOptions options;
    const auto reject = [&](const char* argument)
    {
        if (options.invalidArgument.empty())
            options.invalidArgument = argument;
    };
    for (int i = 1; i < argc; ++i)
    {
        const auto is = [&](const char* name) { return std::strcmp(argv[i], name) == 0; };
        const auto choose = [&](LaunchMode mode)
        {
            if (options.mode != LaunchMode::Game && options.mode != mode)
                reject(argv[i]);
            options.mode = mode;
        };
        if (is("--smoke"))
            options.smoke = true;
        else if (is("--renderer-checks"))
            choose(LaunchMode::RendererChecks);
        else if (is("--profile-budget"))
            choose(LaunchMode::BudgetProfile);
        else if (is("--preview-sky"))
            choose(LaunchMode::SkyPreview);
        else if (is("--preview-markers"))
            choose(LaunchMode::MarkerPreview);
        else if (is("--show-measurements"))
            options.showMeasurements = true;
        else if (is("--wireframe"))
            options.wireframe = true;
        else if (is("--capture-frames") && i + 1 < argc && argv[i + 1][0] != '\0' &&
                 std::strncmp(argv[i + 1], "--", 2) != 0)
            options.captureDirectory = argv[++i];
        else
            reject(argv[i]);
    }
    if (options.mode == LaunchMode::RendererChecks || options.mode == LaunchMode::BudgetProfile)
        options.smoke = true;
    if (options.mode != LaunchMode::RendererChecks && !options.captureDirectory.empty())
        reject("--capture-frames");
    return options;
}
} // namespace vt

#include "app/launch_options.h"
#include "app_checks.h"
#include <string>
#include <vector>

namespace vt::checks
{
namespace
{
LaunchOptions parse(std::vector<std::string> arguments)
{
    arguments.insert(arguments.begin(), "VulkanTest");
    std::vector<char*> pointers;
    for (auto& argument : arguments)
        pointers.push_back(argument.data());
    return parseLaunchOptions(static_cast<int>(pointers.size()), pointers.data());
}
} // namespace

void launchOptionChecks()
{
    const auto plain = parse({});
    expect(plain.invalidArgument.empty() && !plain.smoke && plain.heatHaze, "no options start a normal game");

    const auto checks = parse({"--preview-sky", "--renderer-checks", "--capture-frames", "out/frames"});
    expect(checks.invalidArgument.empty() && checks.rendererChecks && checks.smoke && checks.previewMarkers &&
               !checks.previewSky && checks.captureDirectory == "out/frames",
           "renderer checks imply a short run with markers and replace the sky preview");

    expect(parse({"--smoke", "--renderer-check", "--typo"}).invalidArgument == "--renderer-check",
           "the first unknown option is reported");
    expect(parse({"--renderer-checks", "--capture-frames"}).invalidArgument == "--capture-frames",
           "a missing capture folder is reported");
    const auto swallowed = parse({"--renderer-checks", "--capture-frames", "--no-heat-haze"});
    expect(swallowed.invalidArgument == "--capture-frames" && swallowed.captureDirectory.empty(),
           "a following option is not consumed as a capture folder");
    const auto emptyFolder = parse({"--capture-frames", ""});
    expect(emptyFolder.invalidArgument == "--capture-frames" && emptyFolder.captureDirectory.empty(),
           "an empty capture folder is rejected");
}
} // namespace vt::checks

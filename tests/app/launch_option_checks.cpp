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
    expect(plain.invalidArgument.empty() && plain.mode == LaunchMode::Game && !plain.smoke,
           "no options start a normal game");

    const auto checks = parse({"--renderer-checks", "--capture-frames", "out/frames"});
    expect(checks.invalidArgument.empty() && checks.mode == LaunchMode::RendererChecks && checks.smoke &&
               checks.captureDirectory == "out/frames",
           "renderer checks imply a short run");
    const auto sky = parse({"--smoke", "--preview-sky", "--preview-sky"});
    expect(sky.invalidArgument.empty() && sky.mode == LaunchMode::SkyPreview && sky.smoke,
           "a preview can be short, and repeating it changes nothing");

    const auto profile = parse({"--profile-budget"});
    expect(profile.invalidArgument.empty() && profile.mode == LaunchMode::BudgetProfile && profile.smoke,
           "measuring is a short run");
    expect(parse({"--profile-budget", "--capture-frames", "out/frames"}).invalidArgument ==
               "--capture-frames",
           "a measured run saves no frames");

    expect(parse({"--preview-sky", "--renderer-checks"}).invalidArgument == "--renderer-checks" &&
               parse({"--preview-markers", "--preview-sky"}).invalidArgument == "--preview-sky",
           "a second mode is reported instead of being ignored");
    expect(parse({"--capture-frames", "out/frames"}).invalidArgument == "--capture-frames",
           "only renderer checks capture frames");

    expect(parse({"--smoke", "--renderer-check", "--typo"}).invalidArgument == "--renderer-check",
           "the first unknown option is reported");
    expect(parse({"--renderer-checks", "--capture-frames"}).invalidArgument == "--capture-frames",
           "a missing capture folder is reported");
    const auto swallowed = parse({"--renderer-checks", "--capture-frames", "--smoke"});
    expect(swallowed.invalidArgument == "--capture-frames" && swallowed.captureDirectory.empty(),
           "a following option is not consumed as a capture folder");
    const auto emptyFolder = parse({"--capture-frames", ""});
    expect(emptyFolder.invalidArgument == "--capture-frames" && emptyFolder.captureDirectory.empty(),
           "an empty capture folder is rejected");
}
} // namespace vt::checks

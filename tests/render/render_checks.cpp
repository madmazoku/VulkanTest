#include "render_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"swapchain", swapchainChecks},
    {"scene-data", sceneDataChecks},
    {"trail", trailChecks},
    {"pipeline-cache", pipelineCacheChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Render", topics, argc, argv);
}

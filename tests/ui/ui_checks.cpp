#include "ui_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"frame-timings", frameTimingChecks},
    {"game-menu", gameMenuChecks},
    {"mouse-capture", uiInputChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("UI", topics, argc, argv);
}

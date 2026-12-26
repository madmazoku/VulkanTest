#include "ui_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"frame-timings", frameTimingChecks},
    {"mouse-capture", uiInputChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("UI", topics, argc, argv);
}

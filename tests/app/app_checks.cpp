#include "app_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"board-zoom", boardZoomChecks},        {"budget-profile", budgetProfileChecks},
    {"launch-options", launchOptionChecks}, {"game-session", gameSessionChecks},
    {"board-loading", boardLoadingChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("App", topics, argc, argv);
}

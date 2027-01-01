#include "check_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"wall-placement", wallPlacementChecks}, {"throats", throatChecks},
    {"level-values", levelValueChecks},      {"problem-report", problemReportChecks},
    {"start-clamp", startClampChecks},       {"builtin-levels", builtinLevelChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Check", topics, argc, argv);
}

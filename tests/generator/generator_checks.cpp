#include "generator_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"layouts", layoutChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Generator", topics, argc, argv);
}

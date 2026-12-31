#include "level_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"board-objects", boardObjectChecks},
    {"line-contours", lineContourChecks},
    {"floor-seat", floorSeatChecks},
    {"layouts", layoutChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Level", topics, argc, argv);
}

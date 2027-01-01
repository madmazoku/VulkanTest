#include "board_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"altars", altarChecks},
    {"altar-runes", altarRuneChecks},
    {"baselines", baselineChecks},
    {"area-fills", areaFillChecks},
    {"floor-cuts", floorCutChecks},
    {"floor-materials", floorMaterialMapChecks},
    {"layout-meshes", layoutMeshChecks},
    {"mesh", meshChecks},
    {"floor-patches", floorPatchChecks},
    {"pit-shapes", pitShapeChecks},
    {"seat-shapes", seatShapeChecks},
    {"triangle-owners", triangleOwnerChecks},
    {"level-terrain", levelTerrainChecks},
    {"relief", reliefChecks},
    {"short-waves", shortWaveChecks},
    {"relief-route", reliefRouteChecks},
    {"relief-enclosure", reliefEnclosureChecks},
    {"local-relief", localReliefChecks},
    {"inner-walls", innerWallChecks},
    {"wall-profile", wallProfileChecks},
    {"wall-joints", wallJointChecks},
    {"wall-over-pit", wallOverPitChecks},
    {"wall-shapes", wallShapeChecks},
};
} // namespace

int main(int argc, char** argv)
{
    if (argc > 1 && std::strcmp(argv[1], "--print-baselines") == 0)
    {
        printBoardBaselines();
        return 0;
    }
    return runTopics("Board", topics, argc, argv);
}

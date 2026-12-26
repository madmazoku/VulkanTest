#include "board_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"run-clock", runClockChecks},
    {"coasting", coastingChecks},
    {"frame-bounce", frameBounceChecks},
    {"board-acceleration", boardAccelerationChecks},
    {"goal-settling", goalSettlingChecks},
    {"goal-crossing", goalCrossingChecks},
    {"completed-run", completedRunChecks},
    {"cup-entry", cupEntryChecks},
    {"cup-seams", cupSeamChecks},
    {"lava-fall", lavaFallChecks},
    {"pit-bevel", pitBevelChecks},
    {"off-board", offBoardChecks},
    {"checkpoint-timing", checkpointTimingChecks},
    {"checkpoint-passing", checkpointPassingChecks},
    {"checkpoint-switching", checkpointSwitchingChecks},
    {"spin-decay", spinDecayChecks},
    {"sliding", slidingChecks},
    {"floor-materials", floorMaterialChecks},
    {"wall-impacts", wallImpactChecks},
    {"steady-contacts", steadyContactChecks},
    {"corner-contacts", cornerContactChecks},
    {"flight", flightChecks},
    {"openings", openingChecks},
    {"airborne-checkpoint", airborneCheckpointChecks},
    {"floor-seams", floorSeamChecks},
    {"physics-settings", physicsSettingsChecks},
    {"mesh", meshChecks},
    {"floor-patches", floorPatchChecks},
    {"inner-walls", innerWallChecks},
    {"wall-profile", wallProfileChecks},
    {"level-terrain", levelTerrainChecks},
    {"relief", reliefChecks},
    {"short-waves", shortWaveChecks},
    {"relief-route", reliefRouteChecks},
    {"relief-enclosure", reliefEnclosureChecks},
    {"local-relief", localReliefChecks},
    {"altars", altarChecks},
    {"altar-runes", altarRuneChecks},
    {"grass-trail", grassTrailChecks},
    {"floor-pattern", floorPatternChecks},
    {"garden", gardenChecks},
    {"visual-geometry", boardVisualChecks},
    {"layouts", layoutChecks},
    {"layout-meshes", layoutMeshChecks},
    {"baselines", baselineChecks},
    {"wall-placement", wallPlacementChecks},
    {"throats", throatChecks},
    {"level-values", levelValueChecks},
    {"start-clamp", startClampChecks},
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

#include "play_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"body-contacts", bodyContactChecks},
    {"planter", planterChecks},
    {"checkpoint-timing", checkpointTimingChecks},
    {"checkpoint-passing", checkpointPassingChecks},
    {"checkpoint-switching", checkpointSwitchingChecks},
    {"spin-decay", spinDecayChecks},
    {"sliding", slidingChecks},
    {"floor-materials", floorMaterialChecks},
    {"wall-impacts", wallImpactChecks},
    {"wall-on-slope", wallOnSlopeChecks},
    {"steady-contacts", steadyContactChecks},
    {"corner-contacts", cornerContactChecks},
    {"flight", flightChecks},
    {"openings", openingChecks},
    {"airborne-checkpoint", airborneCheckpointChecks},
    {"floor-seams", floorSeamChecks},
    {"goal-settling", goalSettlingChecks},
    {"goal-crossing", goalCrossingChecks},
    {"completed-run", completedRunChecks},
    {"cup-entry", cupEntryChecks},
    {"cup-seams", cupSeamChecks},
    {"grass-trail", grassTrailChecks},
    {"ball-site", ballSiteChecks},
    {"lava-fall", lavaFallChecks},
    {"pit-bevel", pitBevelChecks},
    {"off-board", offBoardChecks},
    {"run-clock", runClockChecks},
    {"coasting", coastingChecks},
    {"frame-bounce", frameBounceChecks},
    {"board-acceleration", boardAccelerationChecks},
    {"respawn-point", respawnPointChecks},
    {"custom-objects", customObjectChecks},
    {"site-events", siteEventChecks},
    {"run-copy", runCopyChecks},
    {"physics-settings", physicsSettingsChecks},
    {"step-events", stepEventChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Play", topics, argc, argv);
}

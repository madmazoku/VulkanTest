#include "view_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
    {"altar-pulses", altarPulseChecks},
    {"camera-choice", cameraChoiceChecks},
    {"framing", framingChecks},
    {"room-light", roomLightChecks},
    {"mirrored-tilt", mirroredTiltChecks},
    {"hill-clearance", hillClearanceChecks},
    {"tall-walls", tallWallChecks},
    {"bounce-view", bounceViewChecks},
    {"hop-shadow", hopShadowChecks},
    {"uphill-wall", uphillWallChecks},
    {"zoom-distance", zoomDistanceChecks},
    {"ball-framing", ballFramingChecks},
    {"garden", gardenChecks},
    {"lava-flash", lavaFlashChecks},
    {"shadows", shadowChecks},
    {"sky", skyChecks},
    {"convection", convectionChecks},
    {"fog-timing", fogTimingChecks},
    {"invalid-fog-timing", invalidFogTimingChecks},
    {"westward-ray", westwardRayChecks},
    {"stone-tops", stoneTopChecks},
    {"open-board", openBoardChecks},
    {"wall-junction", wallJunctionChecks},
    {"moving-corner", movingCornerChecks},
    {"narrow-opening", narrowOpeningChecks},
    {"generated-maze", generatedMazeChecks},
    {"visual-geometry", boardVisualChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("View", topics, argc, argv);
}

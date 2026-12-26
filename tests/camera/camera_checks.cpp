#include "camera_checks.h"

namespace
{
using namespace vt::checks;
constexpr Topic topics[] = {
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
    {"sky", skyChecks},
    {"convection", convectionChecks},
    {"shadows", shadowChecks},
    {"pinch", pinchChecks},
};
} // namespace

int main(int argc, char** argv)
{
    return runTopics("Camera", topics, argc, argv);
}

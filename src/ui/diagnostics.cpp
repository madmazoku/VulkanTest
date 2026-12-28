#include "ui/diagnostics.h"
#include "imgui.h"
#include "input/source_info.h"
#include "ui/display_location.h"
#include "vulkantest_version.h"

namespace vt
{
namespace
{
void drawBindings(const InputFrame& input, bool hasTouch)
{
    ImGui::SeparatorText("Bindings");
    const auto& source = sourceInfo(input.source);
    ImGui::TextWrapped("%s. %s", source.tiltHint, source.bindings);
    if (usesMotion(input.source))
        ImGui::TextWrapped("Lift the device briefly and stop to hop.");
    if (hasTouch)
        ImGui::TextWrapped("Tap Hop to jump. Spread two fingers to zoom in. Pinch to zoom out.");
}

void drawSensorDetails(const MotionDiagnostics& sensor)
{
    ImGui::SeparatorText("Sensor details");
    ImGui::TextWrapped("%s", sensor.name.c_str());
    ImGui::Text("Accel   %+.2f  %+.2f  %+.2f", sensor.acceleration.x, sensor.acceleration.y,
                sensor.acceleration.z);
    ImGui::Text("Gyro    %+.2f  %+.2f  %+.2f", sensor.angularVelocity.x, sensor.angularVelocity.y,
                sensor.angularVelocity.z);
    ImGui::Text("Samples A/G  %u / %u", sensor.accelSamples, sensor.gyroSamples);
}
} // namespace

void drawInputDiagnostics(const StatusView& view)
{
    const auto& input = view.input;
    drawBindings(input, view.hasTouch);
    ImGui::Text("View: %s  |  Display: %s",
                view.camera == CameraMode::BehindGlass ? "Behind glass" : "Tilt board",
                displayLocationName(view.display));
    ImGui::SeparatorText("Input Frame");
    ImGui::TextWrapped("%s  |  %s", sourceInfo(input.source).name,
                       input.available ? "Available" : "Waiting for input");
    ImGui::Text("Tilt X %+.3f    Tilt Y %+.3f", input.tilt.x, input.tilt.y);
    if (usesMotion(input.source))
        ImGui::Text("Board accel X %+.2f  Y %+.2f  Z %+.2f m/s^2", input.boardAcceleration.x,
                    input.boardAcceleration.y, input.boardAcceleration.z);
    ImGui::Text("Zoom delta %+.3f", input.zoomDelta);
    drawSensorDetails(view.diagnostics);
    ImGui::TextDisabled("VulkanTest %s", VULKANTEST_VERSION_STRING);
}
} // namespace vt

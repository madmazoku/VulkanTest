#include "ui/diagnostics.h"
#include "imgui.h"
#include "ui/display_location.h"
#include "vulkantest_version.h"

namespace vt
{
namespace
{
void drawBindings(const InputFrame& input, bool hasTouch)
{
    ImGui::SeparatorText("Bindings");
    switch (input.source)
    {
    case InputSource::Keyboard:
        ImGui::TextWrapped(
            "WASD / arrows: tilt. Space: hop. C: neutral. E / R: zoom in / out. Esc: menu. Q: quit.");
        break;
    case InputSource::Mouse:
        ImGui::TextWrapped("Right-drag: tilt. Left-click the field to hop. Wheel: zoom.");
        break;
    case InputSource::GamepadMotion:
    case InputSource::Stick:
        ImGui::TextWrapped(
            "%s. West (Square / X): hop. South (Cross / A): neutral. R1/RB: zoom in. L1/LB: zoom out. "
            "Start / Options: menu.",
            input.source == InputSource::Stick ? "Left stick: tilt" : "Tilt the controller");
        break;
    case InputSource::DeviceMotion:
        ImGui::TextWrapped("Tilt the device. Tap Menu or Neutral on screen.");
        break;
    default:
        break;
    }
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
    ImGui::TextWrapped("%s  |  %s", sourceName(input.source),
                       input.available ? "Available" : "Waiting for input");
    ImGui::Text("Tilt X %+.3f    Tilt Y %+.3f", input.tiltX, input.tiltY);
    if (usesMotion(input.source))
        ImGui::Text("Board accel X %+.2f  Y %+.2f  Z %+.2f m/s^2", input.boardAcceleration.x,
                    input.boardAcceleration.y, input.boardAcceleration.z);
    ImGui::Text("Zoom delta %+.3f", input.zoomDelta);
    drawSensorDetails(view.diagnostics);
    ImGui::TextDisabled("VulkanTest %s", VULKANTEST_VERSION_STRING);
}
} // namespace vt

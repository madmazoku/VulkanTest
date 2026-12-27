#include "ui/diagnostics.h"
#include "imgui.h"
#include "ui/display_location.h"
#include "view/visibility.h"
#include "vulkantest_version.h"
#include <glm/common.hpp>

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

void drawVisibilityOutline(const VisibilityFrame& frame, const BoardCamera& camera, float scale)
{
    if (frame.polygon.empty())
        return;

    // A planar diagnostic, including over pits and where floor triangles under walls
    // have been removed. Do not let missing floor samples distort the 2D result.
    const auto transform = camera.viewProjection * camera.board;
    const auto* viewport = ImGui::GetMainViewport();
    const auto screen = [&](glm::vec4 clip)
    {
        const auto xy = .5f * (glm::vec2(clip) / clip.w + 1.f);
        return ImVec2(viewport->Pos.x + xy.x * viewport->Size.x, viewport->Pos.y + xy.y * viewport->Size.y);
    };
    auto* draw = ImGui::GetBackgroundDrawList();
    auto previous = transform * glm::vec4(frame.polygon.back(), 0, 1);
    for (const auto point : frame.polygon)
    {
        const auto next = transform * glm::vec4(point, 0, 1);
        // Clip distant uphill edges at the near plane before perspective division.
        if (previous.z >= 0 || next.z >= 0)
        {
            auto a = previous, b = next;
            if (a.z < 0)
                a = glm::mix(a, b, a.z / (a.z - b.z));
            else if (b.z < 0)
                b = glm::mix(b, a, b.z / (b.z - a.z));
            draw->AddLine(screen(a), screen(b), IM_COL32(2, 26, 42, 200), 3.f * scale);
            draw->AddLine(screen(a), screen(b), IM_COL32(100, 255, 225, 255), 1.3f * scale);
        }
        previous = next;
    }
}
} // namespace vt

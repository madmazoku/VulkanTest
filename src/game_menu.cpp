#include "game_menu.h"
#include "display_location.h"
#include "imgui.h"
#include "input/input_strategy.h"
#include "vulkantest_version.h"
#include <algorithm>
#include <glm/geometric.hpp>

namespace vt
{

bool GameMenu::touchOnField(glm::vec2 point) const
{
    return !open_ && !hudButtons_.empty() &&
           std::none_of(hudButtons_.begin(), hudButtons_.end(), [point](glm::vec4 r)
                        { return point.x >= r.x && point.x < r.z && point.y >= r.y && point.y < r.w; });
}

MenuCommands GameMenu::controls(float scale, std::optional<InputSelection> requested, float maxAngleDegrees,
                                GoalState goal)
{
    MenuCommands commands;
    hudButtons_.clear();
    const float buttonHeight = 36 * scale;
    auto capture = [&]() { commands.controlsHovered |= ImGui::IsItemHovered(); };
    auto button = [&](const char* label)
    {
        const bool pressed = ImGui::Button(label, {0, buttonHeight});
        capture();
        if (!open_)
        {
            auto lo = ImGui::GetItemRectMin();
            auto hi = ImGui::GetItemRectMax();
            hudButtons_.emplace_back(lo.x, lo.y, hi.x, hi.y);
        }
        return pressed;
    };

    commands.toggle = button(open_ ? "Resume" : "Menu");
    ImGui::SameLine();
    commands.calibrate = button("Neutral");
    if (goal == GoalState::Complete && !open_)
    {
        if (ImGui::GetContentRegionAvail().x >= 150 * scale)
            ImGui::SameLine();
        commands.newLayout = button("Next layout");
    }
    if (!open_)
        return commands;

    ImGui::SeparatorText("Controls");
    ImGui::TextUnformatted("Input source");
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x, 390 * scale));
    if (refreshSources_ || (sources_.empty() && requested))
    {
        sources_ = availableSdlInputSources();
        refreshSources_ = false;
    }
    const auto selected = std::find_if(sources_.begin(), sources_.end(),
                                       [&](const auto& option) { return requested == option.selection; });
    const char* label = selected != sources_.end() ? selected->label.c_str()
                                                   : (requested ? sourceName(requested->source) : "Auto");
    const bool selecting = ImGui::BeginCombo("##Input source", label);
    capture();
    if (selecting)
    {
        commands.controlsHovered = true;
        if (ImGui::IsWindowAppearing() || refreshSources_)
        {
            sources_ = availableSdlInputSources();
            refreshSources_ = false;
        }
        if (ImGui::Selectable("Auto", !requested))
            commands.chooseSource.emplace(std::nullopt);
        for (const auto& source : sources_)
        {
            if (ImGui::Selectable(source.label.c_str(), requested == source.selection))
                commands.chooseSource.emplace(source.selection);
        }
        ImGui::EndCombo();
    }
    if (selectionFailed_)
        ImGui::TextWrapped("Input source unavailable.");
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * 0.63f, 300 * scale));
    if (ImGui::SliderFloat("Max tilt", &maxAngleDegrees, 5, 60, "%.0f deg"))
        commands.maxAngleDegrees = maxAngleDegrees;
    capture();

    int choice = static_cast<int>(camera_);
    constexpr const char* modes[] = {"Auto", "Tilt board", "Behind glass"};
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * 0.63f, 300 * scale));
    if (ImGui::Combo("Camera", &choice, modes, IM_ARRAYSIZE(modes)))
        camera_ = static_cast<CameraChoice>(choice);
    capture();

    ImGui::SeparatorText("Level");
    commands.restart = button("Restart");
    ImGui::SameLine();
    commands.newLayout = button("New layout");
    return commands;
}

void GameMenu::status(const InputFrame& frame, const MotionDiagnostics& diagnostics, const WorldFrame& world,
                      CameraMode camera, DisplayLocation display, bool hasTouch) const
{
    if (open_)
    {
        // Diagnostics are drawn after input is polled, so they must stay non-interactive.
        ImGui::SeparatorText("Bindings");
        switch (frame.source)
        {
        case InputSource::Keyboard:
            ImGui::TextWrapped(
                "WASD / arrows: tilt. E / R: zoom in / out. C / Space: neutral. Esc: menu. Q: quit.");
            break;
        case InputSource::Mouse:
            ImGui::TextWrapped("Right-drag: tilt. Wheel: zoom. Click Menu or Neutral on screen.");
            break;
        case InputSource::GamepadMotion:
        case InputSource::Stick:
            ImGui::TextWrapped(
                "%s. R1/RB: zoom in. L1/LB: zoom out. South (Cross / A): neutral. Start / Options: menu.",
                frame.source == InputSource::Stick ? "Left stick: tilt" : "Tilt the controller");
            break;
        case InputSource::PhoneMotion:
            ImGui::TextWrapped("Tilt the device. Tap Menu or Neutral on screen.");
            break;
        default:
            break;
        }
        if (hasTouch)
            ImGui::TextWrapped("Spread two fingers on the board to zoom in. Pinch to zoom out.");
        ImGui::Text("View: %s  |  Display: %s",
                    camera == CameraMode::BehindGlass ? "Behind glass" : "Tilt board",
                    displayLocationName(display));
        ImGui::SeparatorText("Input Frame");
        ImGui::TextWrapped("%s  |  %s", sourceName(frame.source),
                           frame.available ? "Available" : "Waiting for input");
        ImGui::Text("Tilt X %+.3f    Tilt Y %+.3f", frame.tiltX, frame.tiltY);
        ImGui::Text("Zoom delta %+.3f", frame.zoomDelta);
        ImGui::SeparatorText("Sensor details");
        ImGui::TextWrapped("%s", diagnostics.name.c_str());
        ImGui::Text("Accel   %+.2f  %+.2f  %+.2f", diagnostics.acceleration.x, diagnostics.acceleration.y,
                    diagnostics.acceleration.z);
        ImGui::Text("Gyro    %+.2f  %+.2f  %+.2f", diagnostics.angularVelocity.x,
                    diagnostics.angularVelocity.y, diagnostics.angularVelocity.z);
        ImGui::Text("Samples A/G  %u / %u", diagnostics.accelSamples, diagnostics.gyroSamples);
        ImGui::TextDisabled("VulkanTest %s", VULKANTEST_VERSION_STRING);
        return;
    }
    if (world.goal == GoalState::Complete)
    {
        ImGui::TextColored({.70f, 1, .54f, 1}, "Goal reached!");
    }
    else if (world.falling)
    {
        ImGui::TextColored({1, .61f, .46f, 1}, "Fell in a hole");
    }
    else if (world.goal == GoalState::Attracting)
    {
        ImGui::TextColored({1, .8f, .42f, 1}, "Level the board to settle");
    }
    else
    {
        ImGui::TextColored({1, .8f, .42f, 1}, "Roll to the gold ring");
        if (world.tick < 180 || glm::length(world.ball.velocity) < 0.03f)
        {
            switch (frame.source)
            {
            case InputSource::Mouse:
                ImGui::TextUnformatted("Right-drag to tilt");
                break;
            case InputSource::Keyboard:
                ImGui::TextUnformatted("Hold WASD or the arrow keys");
                break;
            case InputSource::PhoneMotion:
                ImGui::TextUnformatted("Tilt your phone");
                break;
            case InputSource::GamepadMotion:
                ImGui::TextUnformatted("Tilt your controller");
                break;
            case InputSource::Stick:
                ImGui::TextUnformatted("Tilt with the stick");
                break;
            default:
                break;
            }
        }
    }
}

} // namespace vt

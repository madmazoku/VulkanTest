#include "ui/game_menu.h"
#include "imgui.h"
#include "input/input_strategy.h"
#include "play/simulation.h"
#include "ui/display_location.h"
#include "ui/frame_timings.h"
#include "view/visibility.h"
#include "vulkantest_version.h"
#include <algorithm>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>

namespace vt
{

namespace
{
struct ForgetSpeed
{
    const char* label;
    float halfLivesPerSecond;
};
constexpr ForgetSpeed forgetSpeeds[] = {{"Never", 0},
                                        {"Half in 2 min", 1.f / 120},
                                        {"Half in 1 min", 1.f / 60},
                                        {"Half in 30 s", 1.f / 30},
                                        {"Half in 15 s", 1.f / 15},
                                        {"Half in 10 s", 1.f / 10},
                                        {"Half in 9 s", 1.f / 9},
                                        {"Half in 8 s", 1.f / 8},
                                        {"Half in 7 s", 1.f / 7},
                                        {"Half in 6 s", 1.f / 6},
                                        {"Half in 5 s", 1.f / 5},
                                        {"Half in 4 s", 1.f / 4},
                                        {"Half in 3 s", 1.f / 3},
                                        {"Half in 2 s", 1.f / 2},
                                        {"Half in 1 s", 1.f / 1},
                                        {"Half in 0.5 s", 2.f},
                                        {"Instant", std::numeric_limits<float>::infinity()}};
constexpr auto defaultSpeed = std::ranges::find(forgetSpeeds, 1.f / 3, &ForgetSpeed::halfLivesPerSecond);
static_assert(defaultSpeed != std::end(forgetSpeeds));

void drawRunHud(const WorldFrame& world, std::size_t checkpointCount)
{
    // Integer simulation ticks keep the displayed tenth stable at every render rate.
    constexpr auto ticksPerTenth = BoardSimulation::ticksPerSecond / 10;
    static_assert(BoardSimulation::ticksPerSecond % 10 == 0);
    const auto tenths = world.runTicks() / ticksPerTenth;
    ImGui::Text("%02llu:%02llu.%llu", static_cast<unsigned long long>(tenths / 600),
                static_cast<unsigned long long>(tenths / 10 % 60),
                static_cast<unsigned long long>(tenths % 10));
    ImGui::SameLine();

    // The embedded font has no skull glyph. Draw a small silhouette at text height.
    const float size = ImGui::GetFontSize();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    auto point = [&](float x, float y) { return ImVec2(p.x + size * x, p.y + size * y); };
    auto* draw = ImGui::GetWindowDrawList();
    const ImU32 skull = ImGui::GetColorU32(world.falling ? ImVec4(1, .61f, .46f, 1)
                                                         : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    const ImU32 cutout = IM_COL32(16, 22, 29, 255);
    draw->AddCircleFilled(point(.5f, .40f), .39f * size, skull);
    draw->AddRectFilled(point(.25f, .55f), point(.75f, .89f), skull, .06f * size);
    draw->AddCircleFilled(point(.34f, .42f), .11f * size, cutout);
    draw->AddCircleFilled(point(.66f, .42f), .11f * size, cutout);
    draw->AddTriangleFilled(point(.50f, .54f), point(.43f, .66f), point(.57f, .66f), cutout);
    draw->AddLine(point(.42f, .76f), point(.42f, .89f), cutout, .06f * size);
    draw->AddLine(point(.58f, .76f), point(.58f, .89f), cutout, .06f * size);
    ImGui::Dummy({size, size});
    ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
    ImGui::Text("%u", world.losses);
    if (checkpointCount)
    {
        ImGui::SameLine();
        const ImVec2 origin = ImGui::GetCursorScreenPos();
        const ImVec2 center{origin.x + size * .5f, origin.y + size * .5f};
        const ImU32 checkpoint = ImGui::GetColorU32({.69f, .51f, 1.f, 1.f});
        draw->AddCircle(center, .42f * size, checkpoint, 0, size * .08f);
        draw->AddCircle(center, .25f * size, checkpoint, 0, size * .07f);
        ImGui::Dummy({size, size});
        ImGui::SameLine(0, ImGui::GetStyle().ItemInnerSpacing.x);
        ImGui::Text("%zu/%zu", world.visitedCheckpointCount(), checkpointCount);
    }
}
} // namespace

GameMenu::GameMenu(bool showVisibility, bool showMeasurements, bool heatHaze, bool wireframe)
    : showMeasurements_(showMeasurements), showVisibility_(showVisibility), heatHaze_(heatHaze),
      wireframe_(wireframe), forgetSpeed_(static_cast<int>(defaultSpeed - forgetSpeeds))
{
}

float GameMenu::forgetRate() const
{
    return forgetSpeeds[forgetSpeed_].halfLivesPerSecond;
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

void GameMenu::scrollByTouch()
{
    const auto& io = ImGui::GetIO();
    if (!open_ || io.MouseSource != ImGuiMouseSource_TouchScreen ||
        !ImGui::IsMouseDown(ImGuiMouseButton_Left))
    {
        touchScroll_ = false;
        return;
    }
    if (ImGui::IsMouseClicked(ImGuiMouseButton_Left))
        touchScroll_ = ImGui::IsWindowHovered() && !ImGui::IsAnyItemHovered() && !ImGui::IsAnyItemActive();
    if (touchScroll_ && ImGui::IsMouseDragging(ImGuiMouseButton_Left))
        ImGui::SetScrollY(ImGui::GetScrollY() - io.MouseDelta.y);
}

bool GameMenu::touchOnField(glm::vec2 point) const
{
    return !open_ && !hudButtons_.empty() &&
           std::none_of(hudButtons_.begin(), hudButtons_.end(), [point](glm::vec4 r)
                        { return point.x >= r.x && point.x < r.z && point.y >= r.y && point.y < r.w; });
}

MenuCommands GameMenu::controls(float scale, std::optional<InputSelection> requested, float maxAngleDegrees,
                                GoalState goal, const BoardPhysicsSettings& physics,
                                const BoardPhysicsSettings& defaults, float appliedMaxSlope,
                                std::optional<std::uint32_t> seed, bool hasTouch)
{
    MenuCommands commands;
    if (ImGui::IsKeyPressed(ImGuiKey_F3, false))
        wireframe_ = !wireframe_;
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
    if (hasTouch && !open_ && goal != GoalState::Complete)
    {
        if (ImGui::GetContentRegionAvail().x >= 75 * scale)
            ImGui::SameLine();
        commands.hop = button("Hop");
    }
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

    ImGui::Checkbox("Vibration", &vibrationEnabled_);
    capture();

    ImGui::SeparatorText("Level");
    if (seed)
        ImGui::Text("Seed %u", *seed);
    commands.restart = button("Restart");
    ImGui::SameLine();
    commands.newLayout = button("New layout");

    adjustingSky_ = false;
    if (ImGui::CollapsingHeader("Visualization"))
    {
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .6f, 300 * scale));
        ImGui::SliderInt("Forget rate", &forgetSpeed_, 0, IM_ARRAYSIZE(forgetSpeeds) - 1,
                         forgetSpeeds[forgetSpeed_].label, ImGuiSliderFlags_NoInput);
        capture();
        ImGui::Checkbox("Show sight outline", &showVisibility_);
        capture();
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .56f, 300 * scale));
        ImGui::SliderInt("Sky brightness", &skyPercent_, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
        adjustingSky_ = ImGui::IsItemActive();
        capture();
        ImGui::Checkbox("Lava heat haze", &heatHaze_);
        capture();
        ImGui::Checkbox("Wireframe overlay", &wireframe_);
        capture();
        if (!hasTouch)
        {
            ImGui::SameLine();
            ImGui::TextDisabled("F3");
        }
    }

    if (ImGui::CollapsingHeader("Physics"))
    {
        if (!physicsDraft_)
            physicsDraft_ = physics;
        auto& draft = *physicsDraft_;
        const auto slider =
            [&](const char* label, float& value, float minimum, float maximum, const char* format)
        {
            ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .56f, 280 * scale));
            ImGui::SliderFloat(label, &value, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
        };
        slider("Terrain relief", draft.terrain.relief, 0, 2, "%.2f R");
        slider("Feature size", draft.terrain.scale, TerrainSettings::minScale, TerrainSettings::maxScale,
               "%.1f R");
        ImGui::Text("Applied max terrain slope: %.1f deg", appliedMaxSlope);
        slider("Ball mass", draft.ball.mass, .05f, 2.0f, "%.2f kg");
        slider("Ball radius", draft.ball.radius, .15f, .60f, "%.2f u");
        slider("Inertia ratio", draft.ball.inertiaRatio, .10f, 1.0f, "%.2f");
        constexpr const char* materials[] = {"Ball", "Smooth floor", "Border",
                                             "Hole", "Rough floor",  "Cup bottom"};
        static_assert(IM_ARRAYSIZE(materials) == 1 + defaultSurfaceMaterials.size());
        ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .56f, 280 * scale));
        ImGui::Combo("Material", &physicsMaterial_, materials, IM_ARRAYSIZE(materials));
        auto& material = physicsMaterial_ == 0 ? draft.ball.material : draft.surfaces[physicsMaterial_ - 1];
        slider("Static friction", material.staticFriction, 0, 1.5f, "%.2f");
        slider("Sliding friction", material.slidingFriction, 0, material.staticFriction, "%.2f");
        material.slidingFriction = std::min(material.staticFriction, material.slidingFriction);
        slider("Rolling resistance", material.rollingResistance, 0, .15f, "%.3f");
        slider("Restitution", material.restitution, 0, 1, "%.2f");
        ImGui::Checkbox("Show live measurements", &showMeasurements_);
        if (button("Apply and replay"))
            commands.restartWithPhysics = draft;
        if (ImGui::GetContentRegionAvail().x >= 330 * scale)
            ImGui::SameLine();
        if (button("Reset and replay"))
        {
            draft = defaults;
            commands.restartWithPhysics = draft;
        }
        if (!physicsError_.empty())
            ImGui::TextWrapped("%s", physicsError_.c_str());
    }
    return commands;
}

void GameMenu::status(const InputFrame& frame, const MotionDiagnostics& diagnostics, const WorldFrame& world,
                      const LevelDefinition& level, CameraMode camera, DisplayLocation display, bool hasTouch,
                      const FrameStats& stats, bool markerPreview) const
{
    drawRunHud(world, level.checkpointCount());
    if (markerPreview && !open_ && !showMeasurements_)
    {
        ImGui::TextDisabled("Marker preview");
        return;
    }
    if (open_)
    {
        // Diagnostics are drawn after input is polled, so they must stay non-interactive.
        ImGui::SeparatorText("Bindings");
        switch (frame.source)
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
                frame.source == InputSource::Stick ? "Left stick: tilt" : "Tilt the controller");
            break;
        case InputSource::DeviceMotion:
            ImGui::TextWrapped("Tilt the device. Tap Menu or Neutral on screen.");
            break;
        default:
            break;
        }
        if (frame.source == InputSource::DeviceMotion || frame.source == InputSource::GamepadMotion)
            ImGui::TextWrapped("Lift the device briefly and stop to hop.");
        if (hasTouch)
            ImGui::TextWrapped("Tap Hop to jump. Spread two fingers to zoom in. Pinch to zoom out.");
        ImGui::Text("View: %s  |  Display: %s",
                    camera == CameraMode::BehindGlass ? "Behind glass" : "Tilt board",
                    displayLocationName(display));
        ImGui::SeparatorText("Input Frame");
        ImGui::TextWrapped("%s  |  %s", sourceName(frame.source),
                           frame.available ? "Available" : "Waiting for input");
        ImGui::Text("Tilt X %+.3f    Tilt Y %+.3f", frame.tiltX, frame.tiltY);
        if (frame.source == InputSource::DeviceMotion || frame.source == InputSource::GamepadMotion)
            ImGui::Text("Board accel X %+.2f  Y %+.2f  Z %+.2f m/s^2", frame.boardAcceleration.x,
                        frame.boardAcceleration.y, frame.boardAcceleration.z);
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
    if (showMeasurements_)
    {
        ImGui::BeginGroup();
        if (stats.fps > 0)
        {
            ImGui::Text("FPS %.1f | Avg %.1f (5s)", stats.fps, stats.averageFps);
            ImGui::Text("Min %.1f | Max %.1f", stats.minFps, stats.maxFps);
            ImGui::Text("P95 %.1f ms | Worst %.1f ms", stats.p95Ms, stats.worstMs);
        }
        else
            ImGui::TextDisabled("FPS sampling...");
        if (frame.available &&
            (frame.source == InputSource::DeviceMotion || frame.source == InputSource::GamepadMotion))
            ImGui::Text("Device tilt %+.1f / %+.1f deg", glm::degrees(frame.physicalTilt.right),
                        glm::degrees(frame.physicalTilt.forward));
        const glm::vec2 tilt = glm::degrees(world.tiltRadians);
        ImGui::Text("Board tilt %+.1f / %+.1f deg", tilt.x, tilt.y);
        ImGui::Text("Speed %.2f u/s | Spin %.2f rad/s", glm::length(world.ball.velocity),
                    glm::length(world.ball.angularVelocity));
        ImGui::Text("Spin Z %+.2f rad/s", world.ball.angularVelocity.z);
        if (!world.floorContact && !world.falling)
            ImGui::Text("Airborne | Rise %.2f u", world.riseAboveSupport);
        ImGui::EndGroup();
        const auto low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
        const auto gap = ImGui::GetStyle().ItemSpacing;
        ImGui::GetBackgroundDrawList()->AddRectFilled({low.x - gap.x * .5f, low.y - gap.y * .5f},
                                                      {high.x + gap.x * .5f, high.y + gap.y * .5f},
                                                      IM_COL32(8, 15, 24, 150), gap.y);
    }
    if (world.goal == GoalState::Complete)
    {
        ImGui::TextColored({.70f, 1, .54f, 1}, "Goal reached!");
    }
    else if (world.falling)
    {
        ImGui::TextColored({1, .61f, .46f, 1}, "Ball lost");
    }
    else if (world.goal == GoalState::InGoal)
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
            case InputSource::DeviceMotion:
                ImGui::TextUnformatted("Tilt your device");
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

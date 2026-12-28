#include "ui/run_hud.h"
#include "imgui.h"
#include "play/simulation.h"
#include "shared/altar_colors.h"
#include "ui/frame_timings.h"
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>

namespace vt
{
namespace
{
constexpr ImVec4 goldText{1, .8f, .42f, 1};
constexpr ImVec4 lossText{1, .61f, .46f, 1};
constexpr ImVec4 winText{.70f, 1, .54f, 1};

void drawRunTime(const WorldFrame& world)
{
    // Integer simulation ticks keep the displayed tenth stable at every render rate.
    constexpr auto ticksPerTenth = BoardSimulation::ticksPerSecond / 10;
    static_assert(BoardSimulation::ticksPerSecond % 10 == 0);
    const auto tenths = world.runTicks() / ticksPerTenth;
    ImGui::Text("%02llu:%02llu.%llu", static_cast<unsigned long long>(tenths / 600),
                static_cast<unsigned long long>(tenths / 10 % 60),
                static_cast<unsigned long long>(tenths % 10));
}

void drawSkull(bool falling)
{
    // The embedded font has no skull glyph. Draw a small silhouette at text height.
    const float size = ImGui::GetFontSize();
    const ImVec2 p = ImGui::GetCursorScreenPos();
    auto point = [&](float x, float y) { return ImVec2(p.x + size * x, p.y + size * y); };
    auto* draw = ImGui::GetWindowDrawList();
    const ImU32 skull = ImGui::GetColorU32(falling ? lossText : ImGui::GetStyleColorVec4(ImGuiCol_Text));
    const ImU32 cutout = IM_COL32(16, 22, 29, 255);
    draw->AddCircleFilled(point(.5f, .40f), .39f * size, skull);
    draw->AddRectFilled(point(.25f, .55f), point(.75f, .89f), skull, .06f * size);
    draw->AddCircleFilled(point(.34f, .42f), .11f * size, cutout);
    draw->AddCircleFilled(point(.66f, .42f), .11f * size, cutout);
    draw->AddTriangleFilled(point(.50f, .54f), point(.43f, .66f), point(.57f, .66f), cutout);
    draw->AddLine(point(.42f, .76f), point(.42f, .89f), cutout, .06f * size);
    draw->AddLine(point(.58f, .76f), point(.58f, .89f), cutout, .06f * size);
    ImGui::Dummy({size, size});
}

void drawCheckpointRings()
{
    const float size = ImGui::GetFontSize();
    auto* draw = ImGui::GetWindowDrawList();
    const ImVec2 origin = ImGui::GetCursorScreenPos();
    const ImVec2 center{origin.x + size * .5f, origin.y + size * .5f};
    constexpr auto color = gpu::checkpointColor;
    const ImU32 checkpoint = ImGui::GetColorU32({color.r, color.g, color.b, 1.f});
    draw->AddCircle(center, .42f * size, checkpoint, 0, size * .08f);
    draw->AddCircle(center, .25f * size, checkpoint, 0, size * .07f);
    ImGui::Dummy({size, size});
}

void drawTiltHint(InputSource source)
{
    switch (source)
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
} // namespace

void drawRunHud(const WorldFrame& world, std::size_t checkpointCount)
{
    const float iconGap = ImGui::GetStyle().ItemInnerSpacing.x;
    drawRunTime(world);
    ImGui::SameLine();
    drawSkull(world.fall.has_value());
    ImGui::SameLine(0, iconGap);
    ImGui::Text("%u", world.losses);
    if (checkpointCount)
    {
        ImGui::SameLine();
        drawCheckpointRings();
        ImGui::SameLine(0, iconGap);
        ImGui::Text("%zu/%zu", world.visitedCheckpointCount(), checkpointCount);
    }
}

void drawMeasurements(const StatusView& view)
{
    ImGui::BeginGroup();
    if (view.stats.fps > 0)
    {
        ImGui::Text("FPS %.1f | Avg %.1f (5s)", view.stats.fps, view.stats.averageFps);
        ImGui::Text("Min %.1f | Max %.1f", view.stats.minFps, view.stats.maxFps);
        ImGui::Text("P95 %.1f ms | Worst %.1f ms", view.stats.p95Ms, view.stats.worstMs);
    }
    else
        ImGui::TextDisabled("FPS sampling...");
    if (view.input.available && usesMotion(view.input.source))
        ImGui::Text("Device tilt %+.1f / %+.1f deg", glm::degrees(view.input.physicalTilt.right),
                    glm::degrees(view.input.physicalTilt.forward));
    const glm::vec2 tilt = glm::degrees(view.world.tiltRadians);
    ImGui::Text("Board tilt %+.1f / %+.1f deg", tilt.x, tilt.y);
    ImGui::Text("Speed %.2f m/s | Spin %.2f rad/s", glm::length(view.world.ball.velocity),
                glm::length(view.world.ball.angularVelocity));
    ImGui::Text("Spin Z %+.2f rad/s", view.world.ball.angularVelocity.z);
    if (!view.world.floorContact && !view.world.fall)
        ImGui::Text("Airborne | Rise %.2f m", view.world.riseAboveSupport);
    ImGui::EndGroup();
    const auto low = ImGui::GetItemRectMin(), high = ImGui::GetItemRectMax();
    const auto gap = ImGui::GetStyle().ItemSpacing;
    ImGui::GetBackgroundDrawList()->AddRectFilled({low.x - gap.x * .5f, low.y - gap.y * .5f},
                                                  {high.x + gap.x * .5f, high.y + gap.y * .5f},
                                                  IM_COL32(8, 15, 24, 150), gap.y);
}

void drawGoalHint(const StatusView& view)
{
    const auto& world = view.world;
    if (world.finished)
        ImGui::TextColored(winText, "Goal reached!");
    else if (world.fall)
        ImGui::TextColored(lossText, "Ball lost");
    else if (view.ballInGoal)
        ImGui::TextColored(goldText, "Level the board to settle");
    else
    {
        ImGui::TextColored(goldText, "Roll to the gold ring");
        if (world.tick < 180 || glm::length(world.ball.velocity) < 0.03f)
            drawTiltHint(view.input.source);
    }
}
} // namespace vt

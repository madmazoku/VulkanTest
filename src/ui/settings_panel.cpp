#include "ui/settings_panel.h"
#include "imgui.h"
#include "input/input_strategy.h"
#include "ui/menu_widgets.h"
#include <algorithm>
#include <iterator>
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
static_assert(std::ranges::find(forgetSpeeds, MenuSettings{}.forgetRate, &ForgetSpeed::halfLivesPerSecond) !=
              std::end(forgetSpeeds));
} // namespace

void ControlsPanel::drawSources(MenuWidgets& widgets, const ControlsView& view, MenuCommands& commands)
{
    ImGui::TextUnformatted("Input source");
    widgets.limitWidth(1, 390);
    if (refreshSources_ || (sources_.empty() && view.requestedSource))
    {
        sources_ = availableSdlInputSources();
        refreshSources_ = false;
    }
    const auto selected = std::find_if(sources_.begin(), sources_.end(), [&](const auto& option)
                                       { return view.requestedSource == option.selection; });
    const char* label = selected != sources_.end()
                            ? selected->label.c_str()
                            : (view.requestedSource ? sourceName(view.requestedSource->source) : "Auto");
    const bool selecting = ImGui::BeginCombo("##Input source", label);
    widgets.noteHover();
    if (selecting)
    {
        widgets.captureMouse();
        if (ImGui::IsWindowAppearing() || refreshSources_)
        {
            sources_ = availableSdlInputSources();
            refreshSources_ = false;
        }
        if (ImGui::Selectable("Auto", !view.requestedSource))
            commands.chooseSource.emplace(std::nullopt);
        for (const auto& source : sources_)
        {
            if (ImGui::Selectable(source.label.c_str(), view.requestedSource == source.selection))
                commands.chooseSource.emplace(source.selection);
        }
        ImGui::EndCombo();
    }
    if (selectionFailed_)
        ImGui::TextWrapped("Input source unavailable.");
}

void ControlsPanel::draw(MenuWidgets& widgets, const ControlsView& view, MenuSettings& settings,
                         MenuCommands& commands)
{
    ImGui::SeparatorText("Controls");
    drawSources(widgets, view, commands);

    float maxAngle = view.maxAngleDegrees;
    widgets.limitWidth(.63f, 300);
    if (ImGui::SliderFloat("Max tilt", &maxAngle, 5, 60, "%.0f deg"))
        commands.maxAngleDegrees = maxAngle;
    widgets.noteHover();

    int camera = static_cast<int>(settings.camera);
    constexpr const char* cameras[] = {"Auto", "Tilt board", "Behind glass"};
    widgets.limitWidth(.63f, 300);
    if (ImGui::Combo("Camera", &camera, cameras, IM_ARRAYSIZE(cameras)))
        settings.camera = static_cast<CameraChoice>(camera);
    widgets.noteHover();

    widgets.checkbox("Vibration", settings.vibration);
}

bool drawVisualizationPanel(MenuWidgets& widgets, MenuSettings& settings, bool hasTouch)
{
    if (!ImGui::CollapsingHeader("Visualization"))
        return false;

    const auto current =
        std::ranges::find(forgetSpeeds, settings.forgetRate, &ForgetSpeed::halfLivesPerSecond);
    int speed = static_cast<int>(current - std::begin(forgetSpeeds));
    widgets.limitWidth(.6f, 300);
    if (ImGui::SliderInt("Forget rate", &speed, 0, IM_ARRAYSIZE(forgetSpeeds) - 1, forgetSpeeds[speed].label,
                         ImGuiSliderFlags_NoInput))
        settings.forgetRate = forgetSpeeds[speed].halfLivesPerSecond;
    widgets.noteHover();
    widgets.checkbox("Show sight outline", settings.showVisibility);

    widgets.limitWidth(.56f, 300);
    ImGui::SliderInt("Sky brightness", &settings.skyPercent, 0, 200, "%d%%", ImGuiSliderFlags_AlwaysClamp);
    const bool adjustingSky = ImGui::IsItemActive();
    widgets.noteHover();

    widgets.checkbox("Lava heat haze", settings.heatHaze);
    widgets.checkbox("Wireframe overlay", settings.wireframe);
    if (!hasTouch)
    {
        ImGui::SameLine();
        ImGui::TextDisabled("F3");
    }
    return adjustingSky;
}
} // namespace vt

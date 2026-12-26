#include "ui/physics_panel.h"
#include "imgui.h"
#include "ui/menu_widgets.h"
#include <algorithm>

namespace vt
{
void PhysicsPanel::draw(MenuWidgets& widgets, const ControlsView& view, MenuSettings& settings,
                        MenuCommands& commands)
{
    if (!ImGui::CollapsingHeader("Physics"))
        return;
    if (!draft_)
        draft_ = view.physics;
    auto& draft = *draft_;
    const auto slider = [&](const char* label, float& value, float minimum, float maximum, const char* format)
    {
        widgets.limitWidth(.56f, 280);
        ImGui::SliderFloat(label, &value, minimum, maximum, format, ImGuiSliderFlags_AlwaysClamp);
        widgets.noteHover();
    };
    slider("Terrain relief", draft.terrain.relief, 0, 2, "%.2f R");
    slider("Feature size", draft.terrain.scale, TerrainSettings::minScale, TerrainSettings::maxScale,
           "%.1f R");
    ImGui::Text("Applied max terrain slope: %.1f deg", view.appliedMaxSlope);
    slider("Ball mass", draft.ball.mass, .05f, 2.0f, "%.2f kg");
    slider("Ball radius", draft.ball.radius, .15f, .60f, "%.2f u");
    slider("Inertia ratio", draft.ball.inertiaRatio, .10f, 1.0f, "%.2f");
    constexpr const char* materials[] = {"Ball", "Smooth floor", "Border",
                                         "Hole", "Rough floor",  "Cup bottom"};
    static_assert(IM_ARRAYSIZE(materials) == 1 + defaultSurfaceMaterials.size());
    widgets.limitWidth(.56f, 280);
    ImGui::Combo("Material", &material_, materials, IM_ARRAYSIZE(materials));
    widgets.noteHover();
    auto& material = material_ == 0 ? draft.ball.material : draft.surfaces[material_ - 1];
    slider("Static friction", material.staticFriction, 0, 1.5f, "%.2f");
    slider("Sliding friction", material.slidingFriction, 0, material.staticFriction, "%.2f");
    material.slidingFriction = std::min(material.staticFriction, material.slidingFriction);
    slider("Rolling resistance", material.rollingResistance, 0, .15f, "%.3f");
    slider("Restitution", material.restitution, 0, 1, "%.2f");
    widgets.checkbox("Show live measurements", settings.showMeasurements);

    if (widgets.button("Apply and replay"))
        commands.restartWithPhysics = draft;
    widgets.continueRowIfWider(330);
    if (widgets.button("Reset and replay"))
    {
        draft = view.defaultPhysics;
        commands.restartWithPhysics = draft;
    }
    if (!error_.empty())
        ImGui::TextWrapped("%s", error_.c_str());
}
} // namespace vt

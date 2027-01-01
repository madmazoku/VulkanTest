#include "level/area_outline.h"
#include "level/area_fill.h"
#include <utility>

namespace vt
{
std::vector<AreaOutline> outlinesOf(const LevelLayout& layout, SurfaceLevel level)
{
    std::vector<AreaOutline> outlines;
    for (std::size_t i = 0; i < layout.areas.size(); ++i)
    {
        const auto& area = layout.areas[i];
        const auto& material = materialIn(layout.materials, area.material);
        if (material.level != level)
            continue;
        const auto add = [&](std::vector<glm::vec2> outline)
        { outlines.push_back({makeOutline(std::move(outline)), i, area.material, material.fill}); };
        for (const auto& contour : area.contours)
            if (!material.fill)
                add(contour);
            else
                for (auto& piece : material.fill->footprint(contour))
                    add(std::move(piece));
    }
    return outlines;
}
} // namespace vt

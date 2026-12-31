#include "board/area_mesh.h"
#include <utility>

namespace vt
{
std::vector<FilledArea> filledAreas(const LevelLayout& level)
{
    std::vector<FilledArea> fills;
    const auto add = [&](SurfaceLevel surfaceLevel, BoardPart part)
    {
        std::uint32_t pit = 0;
        for (auto& outline : outlinesOf(level, surfaceLevel))
            if (outline.fill)
                fills.push_back({.outline = std::move(outline),
                                 .owner = {part, part == BoardPart::Pit ? pit++ : 0u},
                                 .rim = {},
                                 .corners = {}});
    };
    add(SurfaceLevel::Pit, BoardPart::Pit);
    add(SurfaceLevel::Wall, BoardPart::Wall);
    return fills;
}

void buildFills(std::vector<glm::vec3>& vertices, std::vector<BoardMeshTriangle>& triangles,
                std::span<const FilledArea> fills, const LevelLayout& level, const GroundHeight& ground)
{
    for (const auto& area : fills)
    {
        const auto material = area.outline.material;
        FilledPlace place{materialIn(level.materials, material).level, {}, area.corners, ground};
        MeshBuilder smooth{.vertices = vertices, .triangles = triangles, .indices = {}, .owner = area.owner};
        for (const auto index : area.rim)
        {
            place.rim.push_back(vertices[index]);
            smooth.indices.emplace(vertices[index], index);
        }
        for (const auto& patch : area.outline.fill->surface(place))
        {
            MeshBuilder apart{
                .vertices = vertices, .triangles = triangles, .indices = {}, .owner = area.owner};
            auto& mesh = patch.joinsFloor ? smooth : apart;
            for (const auto& [a, b, c] : patch.triangles)
                mesh.triangle({patch.surface, material}, a, b, c);
        }
    }
}
} // namespace vt

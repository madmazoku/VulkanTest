#include "board/area_mesh.h"
#include "board/fillet.h"
#include <glm/common.hpp>
#include <utility>

namespace vt
{
namespace
{
// The upright face over one side of the contour, between the rim of the floor and the edge of the surface.
// It looks out of the area where the surface is higher and into it where the floor is higher. Both parts
// can meet in one side. They look in opposite directions, so they share no vertices.
void addSide(std::vector<SurfacePatch>& patches, const FilledPlace& place, const AreaSurface& surface,
             std::size_t side)
{
    SurfacePatch outer{.surface = sideSurface(place.level), .triangles = {}}, inner = outer;
    for (auto i = place.corners[side]; i < place.corners[side + 1]; ++i)
    {
        const auto p = place.rim[i], q = place.rim[(i + 1) % place.rim.size()];
        const glm::vec3 a(glm::vec2(p), surface.edge[i][0]), b(glm::vec2(q), surface.edge[i][1]);
        const float first = a.z - p.z, last = b.z - q.z; // Heights of the face at both ends.
        if (first * last < 0)
        {
            const auto crossing = glm::mix(p, q, first / (first - last));
            (first > 0 ? outer : inner).triangles.push_back({p, crossing, a});
            (last > 0 ? outer : inner).triangles.push_back({crossing, q, b});
        }
        else if (first != 0 || last != 0)
            (first + last > 0 ? outer : inner).quad(p, q, b, a);
    }
    for (auto* patch : {&outer, &inner})
        if (!patch->triangles.empty())
            patches.push_back(std::move(*patch));
}
} // namespace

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
    add(SurfaceLevel::Floor, BoardPart::Terrain);
    add(SurfaceLevel::Wall, BoardPart::Wall);
    return fills;
}

std::vector<FilledSurface> buildFills(std::vector<glm::vec3>& vertices,
                                      std::vector<BoardMeshTriangle>& triangles,
                                      std::span<const FilledArea> fills, const LevelLayout& level,
                                      const GroundHeight& ground)
{
    std::vector<FilledSurface> result;
    for (const auto& area : fills)
    {
        const auto material = area.outline.material;
        const auto& properties = materialIn(level.materials, material);
        const auto surfaceLevel = properties.level;
        FilledPlace place{surfaceLevel, topSurface(properties), levelHeight(level, surfaceLevel),
                          {},           area.corners,           ground};
        MeshBuilder smooth{.vertices = vertices, .triangles = triangles, .indices = {}, .owner = area.owner};
        for (const auto index : area.rim)
        {
            place.rim.push_back(vertices[index]);
            smooth.indices.emplace(vertices[index], index);
        }
        if (area.outline.fill->roundsEdge())
            place.rim = buildLip(smooth, {sideSurface(surfaceLevel), material}, place);
        auto surface = area.outline.fill->surface(place);
        result.push_back({surface.highest, std::move(surface.cracks)});
        for (std::size_t side = 0; side + 1 < place.corners.size(); ++side)
            addSide(surface.patches, place, surface, side);
        for (const auto& patch : surface.patches)
        {
            MeshBuilder apart{
                .vertices = vertices, .triangles = triangles, .indices = {}, .owner = area.owner};
            auto& mesh = patch.joinsFloor ? smooth : apart;
            for (const auto& [a, b, c] : patch.triangles)
                mesh.triangle({patch.surface, material}, a, b, c);
        }
    }
    return result;
}
} // namespace vt

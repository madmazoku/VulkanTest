#include "board/floor_mesh.h"
#include "board/contour.h"
#include "board/floor_grid.h"
#include "board/hole_mesh.h"
#include "board/terrain_relief.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <utility>

namespace vt
{
namespace
{
void sortUnique(std::vector<float>& points)
{
    std::sort(points.begin(), points.end());
    points.erase(std::unique(points.begin(), points.end()), points.end());
}

std::vector<float> floorAxis(const LevelDefinition& level, std::span<const PlacedSeat> seats, int axis)
{
    const float half = level.halfSize[axis];
    std::vector<float> lines{-half, half};
    if (level.terrain.relief > 0)
    {
        for (int i = int(std::floor(-half / terrainSpacing)) + 1; i * terrainSpacing < half; ++i)
            lines.push_back(i * terrainSpacing);
        sortUnique(lines);
        return lines;
    }
    // Raised platforms carry their own profile. Only legacy hills and bowls
    // need extra samples on the flat background grid.
    std::vector<FloorSeat> legacy;
    for (const auto& object : level.objects())
        if (const auto& seat = object->seat();
            seat.shape && std::ranges::find(seats, seat.center, &FloorSeat::center) == seats.end())
            legacy.push_back(seat);
    for (int i = 1; i * terrainSpacing < 2 * half; ++i)
    {
        const float p = -half + i * terrainSpacing;
        const auto crosses = [&](const FloorSeat& seat)
        { return std::abs(p - seat.center[axis]) <= seat.radius + 2 * terrainSpacing; };
        if (((!level.holes.empty() || level.raisedAltars) && i % 5 == 0) ||
            std::ranges::any_of(legacy, crosses))
            lines.push_back(p);
    }
    sortUnique(lines);
    return lines;
}

} // namespace

std::vector<PlacedSeat> placeSeats(const LevelLayout& layout, const BoardObjects& objects)
{
    std::vector<PlacedSeat> seats;
    if (!layout.raisedAltars)
        return seats;
    for (std::uint32_t i = 0; i < objects.size(); ++i)
    {
        const auto& seat = objects[i]->seat();
        const float radius = seat.socketRadius();
        if (radius <= 0 || glm::any(glm::greaterThanEqual(glm::abs(seat.center) + radius, layout.halfSize)))
            continue;
        if (std::ranges::any_of(layout.holes,
                                [&](const auto& hole)
                                {
                                    return hole.radius > 0 &&
                                           glm::distance(seat.center, hole.center) < radius + hole.radius;
                                }) ||
            std::ranges::any_of(
                seats, [&](const auto& other)
                { return glm::distance(seat.center, other.center) < radius + other.socketRadius(); }))
            continue;
        seats.push_back({seat, i});
    }
    return seats;
}

void buildFloor(MeshBuilder& mesh, const LevelDefinition& level, std::span<const PlacedSeat> seats)
{
    auto xs = floorAxis(level, seats, 0), ys = floorAxis(level, seats, 1);
    // A cut needs at least one crossing to avoid a polygon with an interior
    // hole. This is only needed for small custom openings on a coarse flat floor.
    const auto split = [&](glm::vec2 p, float r)
    {
        if (r <= 0)
            return;
        auto contains = [](const std::vector<float>& lines, float center, float radius)
        {
            auto it = std::upper_bound(lines.begin(), lines.end(), center - radius + 1.e-5f);
            return it != lines.end() && *it < center + radius - 1.e-5f;
        };
        if (!contains(xs, p.x, r) && !contains(ys, p.y, r))
            xs.insert(std::lower_bound(xs.begin(), xs.end(), p.x), p.x);
    };
    for (auto hole : level.holes)
        split(hole.center, hole.radius);
    for (const auto& seat : seats)
        split(seat.center, seat.socketRadius());
    mesh.indices.reserve(xs.size() * ys.size() + level.holes.size() * 200);
    FloorGrid grid(std::move(xs), std::move(ys));
    const auto rim = circleDirections(2 * holeCircleHalfSegments);
    for (std::uint32_t i = 0; i < level.holes.size(); ++i)
    {
        const auto& hole = level.holes[i];
        if (hole.radius <= 0)
            continue;
        mesh.owner = {BoardPart::Pit, i};
        buildHole(mesh, hole.center, grid.cut(circleContour(hole.center, hole.radius, rim)).boundary);
    }
    for (const auto& seat : seats)
    {
        mesh.owner = {BoardPart::Object, seat.object};
        const float radius = seat.socketRadius();
        const auto directions = circleDirections(
            4 * std::max(6, int(std::ceil(glm::half_pi<float>() * radius / terrainSpacing))));
        buildSeat(mesh, seat, directions, grid.cut(circleContour(seat.center, radius, directions)));
    }
    mesh.owner = {};
    grid.fill(mesh);
}
} // namespace vt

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

std::vector<float> floorAxis(const LevelLayout& level, const TerrainSettings& terrain,
                             std::span<const PlacedSeat> seats, int axis)
{
    const float half = level.halfSize[axis];
    std::vector<float> lines{-half, half};
    if (terrain.relief > 0)
    {
        for (int i = int(std::floor(-half / terrainSpacing)) + 1; i * terrainSpacing < half; ++i)
            lines.push_back(i * terrainSpacing);
        sortUnique(lines);
        return lines;
    }
    for (int i = 1; i * terrainSpacing < 2 * half; ++i)
    {
        const float p = -half + i * terrainSpacing;
        if ((!level.holes.empty() || !seats.empty()) && i % 5 == 0)
            lines.push_back(p);
    }
    sortUnique(lines);
    return lines;
}

} // namespace

std::vector<PlacedSeat> placeSeats(const BoardObjects& objects)
{
    std::vector<PlacedSeat> seats;
    for (std::uint32_t i = 0; i < objects.size(); ++i)
        if (const auto& seat = objects[i]->seat(); seat.radius > 0)
            seats.push_back({seat, i});
    return seats;
}

void buildFloor(MeshBuilder& mesh, const LevelLayout& level, const TerrainSettings& terrain,
                std::span<const PlacedSeat> seats)
{
    auto xs = floorAxis(level, terrain, seats, 0), ys = floorAxis(level, terrain, seats, 1);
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

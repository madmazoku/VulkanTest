#include "board/floor_mesh.h"
#include "board/floor_grid.h"
#include "board/terrain_relief.h"
#include "level/contour.h"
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

// A flat floor without cuts needs no inner lines.
std::vector<float> floorAxis(const LevelLayout& level, const TerrainSettings& terrain, bool cuts, int axis)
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
        if (cuts && i % 5 == 0)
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
                std::span<FilledArea> fills, std::span<const PlacedSeat> seats)
{
    const bool cut = !fills.empty() || !seats.empty();
    auto xs = floorAxis(level, terrain, cut, 0), ys = floorAxis(level, terrain, cut, 1);
    // A cut needs at least one crossing to avoid a polygon with an interior
    // hole. This is only needed for small custom openings on a coarse flat floor.
    const auto split = [&](glm::vec2 low, glm::vec2 high)
    {
        auto contains = [](const std::vector<float>& lines, float first, float last)
        {
            auto it = std::upper_bound(lines.begin(), lines.end(), first + 1.e-5f);
            return it != lines.end() && *it < last - 1.e-5f;
        };
        const float middle = .5f * (low.x + high.x);
        if (!contains(xs, low.x, high.x) && !contains(ys, low.y, high.y))
            xs.insert(std::lower_bound(xs.begin(), xs.end(), middle), middle);
    };
    for (const auto& fill : fills)
        split(fill.outline.low, fill.outline.high);
    for (const auto& seat : seats)
        split(seat.center - seat.socketRadius(), seat.center + seat.socketRadius());
    mesh.indices.reserve(xs.size() * ys.size() + fills.size() * 200);
    FloorGrid grid(std::move(xs), std::move(ys));
    std::vector<FloorCut> cuts;
    for (const auto& fill : fills)
        cuts.push_back(grid.cut(fill.outline.outline));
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
    for (std::size_t i = 0; i < fills.size(); ++i)
    {
        for (const auto p : cuts[i].boundary)
            fills[i].rim.push_back(mesh.index({p, 0}));
        fills[i].corners = std::move(cuts[i].sides);
    }
}
} // namespace vt

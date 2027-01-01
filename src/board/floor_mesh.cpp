#include "board/floor_mesh.h"
#include "board/floor_grid.h"
#include "board/terrain_relief.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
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

enum class FloorLines
{
    Edges, // Enough for a flat floor without cuts.
    Coarse,
    Terrain
};

std::vector<float> floorAxis(const LevelLayout& level, FloorLines detail, int axis)
{
    const float half = level.halfSize[axis];
    std::vector<float> lines{-half, half};
    if (detail == FloorLines::Terrain)
    {
        for (int i = int(std::floor(-half / terrainSpacing)) + 1; i * terrainSpacing < half; ++i)
            lines.push_back(i * terrainSpacing);
        sortUnique(lines);
        return lines;
    }
    for (int i = 1; i * terrainSpacing < 2 * half; ++i)
    {
        const float p = -half + i * terrainSpacing;
        if (detail == FloorLines::Coarse && i % 5 == 0)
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
        if (const auto& seat = objects[i]->seat(); seat.cutsFloor())
            seats.push_back({seat, i});
    return seats;
}

void buildFloor(MeshBuilder& mesh, const LevelLayout& level, const TerrainSettings& terrain,
                std::span<FilledArea> fills, std::span<const PlacedSeat> seats)
{
    const auto detail = terrain.relief > 0 || std::ranges::any_of(seats, &PlacedSeat::bendsGround)
                            ? FloorLines::Terrain
                        : !fills.empty() || !seats.empty() ? FloorLines::Coarse
                                                           : FloorLines::Edges;
    auto xs = floorAxis(level, detail, 0), ys = floorAxis(level, detail, 1);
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
        split(seat.rim.low, seat.rim.high);
    mesh.indices.reserve(xs.size() * ys.size() + fills.size() * 200);
    FloorGrid grid(std::move(xs), std::move(ys));
    std::vector<FloorCut> cuts;
    for (const auto& fill : fills)
        cuts.push_back(grid.cut(fill.outline.outline));
    for (const auto& seat : seats)
    {
        mesh.owner = {BoardPart::Object, seat.object};
        buildSeat(mesh, seat, grid.cut(seat.rim.outline));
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

#include "board_checks.h"
#include "check/level_check.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include "level/builtin_levels.h"
#include "level/pit.h"
#include "play/simulation.h"
#include "view/board_drawing.h"
#include "view/visibility.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <vector>

namespace vt::checks
{
namespace
{
constexpr std::size_t wallIndex = 0, pitIndex = 1, floorIndex = 3, platesIndex = 5; // In makeColumnLevel().
constexpr glm::vec2 floorCenter{3.4f, -3.2f};

AreaOutline outlineOf(const LevelLayout& layout, SurfaceLevel level)
{
    for (const auto& outline : outlinesOf(layout, level))
        if (outline.fill)
            return outline;
    expect(false, "The board needs a filled area on every level");
    return {};
}

void checkFootprints(const LevelLayout& layout)
{
    for (const auto level : {SurfaceLevel::Pit, SurfaceLevel::Floor, SurfaceLevel::Wall})
    {
        const auto taken = outlineOf(layout, level);
        const auto& drawn = layout.areas[taken.area].contours.front();
        bool inside = true;
        for (const auto corner : taken.outline)
            inside &= contourContains(drawn, corner);
        const float share = contourArea(taken.outline) / contourArea(drawn);
        expect(inside && share > .5f && share < 1,
               "Columns take up a part of the drawn area and never leave it");
    }
    const auto pit = shaftFill()->footprint(layout.areas[pitIndex].contours.front());
    expect(pit.size() == 1 && pit.front() == layout.areas[pitIndex].contours.front(),
           "An ordinary pit takes up the whole contour");
    expect(cellFill({.width = 6})->footprint(layout.areas[pitIndex].contours.front()).empty(),
           "An area without room for a column stays empty");
}

// Uneven blobs, some with necks too narrow for a column.
void checkRandomContours()
{
    constexpr float width = .5f;
    const auto fill = cellFill({.width = width});
    const float column = .5f * std::sqrt(3.f) * width * width;
    bool inside = true, whole = true, same = true, apart = true;
    std::size_t pieces = 0;
    for (int shape = 0; shape < 60; ++shape)
    {
        std::vector<glm::vec2> contour;
        for (const auto direction : circleDirections(72))
        {
            const float angle = std::atan2(direction.y, direction.x);
            const float radius = 1.6f + .8f * std::sin(2 * angle + float(shape)) +
                                 .5f * std::cos(float(3 + shape % 4) * angle + .7f * float(shape));
            contour.push_back(glm::vec2(.37f * float(shape % 7), -.21f * float(shape % 5)) +
                              radius * direction);
        }
        const auto taken = fill->footprint(contour);
        same &= fill->footprint(contour) == taken;
        pieces += taken.size();
        for (std::size_t i = 0; i < taken.size(); ++i)
        {
            const float columns = contourArea(taken[i]) / column;
            whole &= columns > .99f && std::abs(columns - std::round(columns)) < .01f;
            for (const auto corner : taken[i])
            {
                inside &= contourContains(contour, corner);
                for (std::size_t j = 0; j < taken.size(); ++j)
                    apart &= i == j || !contourContains(taken[j], corner);
            }
        }
    }
    expect(inside && whole && same && apart, "Whole columns stand inside a contour of any shape");
    expect(pieces > 60, "A narrow neck splits the columns into groups");
}

void checkColumns(const BoardMesh& mesh, const LevelLayout& layout)
{
    const auto wall = outlineOf(layout, SurfaceLevel::Wall), pit = outlineOf(layout, SurfaceLevel::Pit);
    bool cut = true;
    for (int y = -45; y <= 95; ++y)
        for (int x = -75; x <= 75; ++x)
        {
            const auto p = .1f * glm::vec2(x, y) + glm::vec2(.013f, .017f);
            const bool open = wall.contains(p) || pit.contains(p);
            if (open || (!wall.closerThan(.01f, p) && !pit.closerThan(.01f, p)))
                cut &= mesh.floorHeightAt(p).has_value() != open;
        }
    expect(cut, "Only a wall and a pit leave the board without a floor");

    const auto wallMaterial = layout.areas[wallIndex].material, pitMaterial = layout.areas[pitIndex].material;
    bool straight = true, inBand = true;
    float low = 5, high = -5, highestStone = -5;
    for (const auto& triangle : mesh.triangles())
    {
        const bool inWall = triangle.material == wallMaterial;
        if ((!inWall && triangle.material != pitMaterial) || triangle.surface == BoardSurface::Lava)
            continue;
        const bool top = triangle.normal.z > .9999f;
        straight &= top || std::abs(triangle.normal.z) < 1e-3f;
        if (!top)
            continue;
        const float z = mesh.vertices()[triangle.vertices[0]].z;
        // The relief lies between -.2 and .2, a top can be .15 above or below it.
        inBand &= std::abs(z - (inWall ? layout.wallHeight : lavaHeight)) < .36f;
        if (inWall)
        {
            low = std::min(low, z);
            high = std::max(high, z);
        }
        else
            highestStone = std::max(highestStone, z);
    }
    expect(straight, "Columns have level tops and upright sides from top to bottom");
    expect(inBand && high - low > .1f,
           "Every column has a height of its own near the terrain moved to its level");
    expect(mesh.wallHeight() == std::max(high, layout.wallHeight) && mesh.pits()[0].bottom == highestStone,
           "The board knows the highest wall and the highest stone");
}

// A surface on the level of the terrain, partly above and partly below it.
void checkFloor(const BoardMesh& mesh, const LevelLayout& layout)
{
    const auto taken = outlineOf(layout, SurfaceLevel::Floor);
    const auto material = layout.areas[floorIndex].material;
    bool level = true, own = true, lawn = true;
    int tops = 0;
    for (const auto& triangle : mesh.triangles())
        if (triangle.material == material && triangle.surface == BoardSurface::Floor)
        {
            const auto [a, b, c] = triangle.vertices;
            const auto middle = (mesh.vertices()[a] + mesh.vertices()[b] + mesh.vertices()[c]) / 3.f;
            ++tops;
            level &= triangle.normal.z > .9999f && std::abs(middle.z) < .33f;
            own &= mesh.floorMaterialAt(middle) == material;
        }
    expect(tops > 100 && level, "The floor of columns is made of level tops near the terrain");
    expect(own, "The columns show and feel their own material up to the edge");
    bool above = false, below = false;
    for (std::size_t i = 0; i < taken.outline.size(); ++i)
    {
        const auto a = taken.outline[i], b = taken.outline[(i + 1) % taken.outline.size()];
        const auto middle = .5f * (a + b), inward = .01f * inwardNormal(a, b);
        const float step = mesh.floorHeight(middle + inward) - mesh.floorHeight(middle - inward);
        above |= step > .02f;
        below |= step < -.02f;
    }
    expect(above && below, "The edge of the columns runs both above and below the terrain");
    for (int y = -95; y <= 95; ++y)
        for (int x = -75; x <= 75; ++x)
            if (const auto p = .1f * glm::vec2(x, y); !taken.closerThan(.2f, p))
                lawn &= mesh.floorMaterialAt({p, 0}) == BoardMaterial::Lawn;
    expect(lawn, "The rest of the drawn area stays lawn");
}

// Only walls hide what is behind them.
void checkSight(const BoardMesh& mesh)
{
    VisibilitySystem visibility(mesh);
    const auto sees = [&](glm::vec2 from, glm::vec2 to)
    {
        const auto polygon = visibility.update(from).polygon;
        return contourContains(polygon, to);
    };
    expect(!sees({.5f, 4}, {-7.3f, 4}) && !sees({-7.3f, 4}, {.5f, 4}), "A wall of columns blocks the view");
    expect(sees({.5f, 4}, {7, 4}), "The view goes across a pit");
    expect(sees({.5f, -3.2f}, {7, -3.2f}) && sees(floorCenter, {7, -3.2f}),
           "The view goes across a floor of columns and starts on it");
}

// Sides and tops leave no gap in the opening of the floor.
void checkClosed(const BoardMesh& mesh, const AreaOutline& taken, BoardSurface topSurface)
{
    double top = 0;
    glm::dvec3 total(0);
    for (const auto& triangle : mesh.triangles())
        if (triangle.material == taken.material)
        {
            const auto [a, b, c] = triangle.vertices;
            const auto u = mesh.vertices()[a], v = mesh.vertices()[b], w = mesh.vertices()[c];
            const auto area = .5 * glm::dvec3(glm::cross(v - u, w - u));
            total += area;
            if (triangle.surface == topSurface)
                top += area.z;
        }
    // The vector area of a surface depends only on its edge: here the rim of the floor.
    glm::dvec2 weight(0);
    const auto& outline = taken.outline;
    for (std::size_t i = 0; i < outline.size(); ++i)
    {
        const auto a = outline[i], b = outline[(i + 1) % outline.size()];
        constexpr int samples = 400;
        for (int k = 0; k < samples; ++k)
        {
            const auto p = glm::mix(a, b, (float(k) + .5f) / samples) - .0005f * inwardNormal(a, b);
            weight += double(mesh.floorHeight(p)) * glm::dvec2(b.y - a.y, a.x - b.x) / double(samples);
        }
    }
    const glm::dvec3 rim(-weight.x, -weight.y, contourArea(outline));
    expectNear({{total.x, rim.x, .01}, {total.y, rim.y, .01}, {total.z, rim.z, .001}, {top, rim.z, .001}},
               "Sides and tops together close exactly the opening in the floor");
}

// Plates of lava close a pit without anything under them and glow along every side.
void checkPlates(const BoardMesh& mesh)
{
    const auto plates = std::ranges::find(mesh.pits(), platesIndex, &Pit::area);
    expect(plates != mesh.pits().end(), "The board needs a pit with plates of lava");
    if (plates == mesh.pits().end())
        return;
    checkClosed(mesh, *plates, BoardSurface::Lava);
    const auto& outline = plates->outline;
    const float side = glm::distance(outline[0], outline[1]);
    const float count = contourArea(outline) / (1.5f * std::sqrt(3.f) * side * side);
    // Two plates share every side except those of the outline.
    expectEqual(plates->cracks.size(), std::size_t(std::lround(3 * count + .5f * float(outline.size()))),
                "Every side of a plate glows once");
    bool whole = true, onPlates = true;
    for (const auto& [a, b] : plates->cracks)
    {
        whole &= a.z == b.z && std::abs(glm::distance(a, b) - side) < .001f;
        onPlates &= plates->closerThan(.001f, glm::vec2(a)) && a.z <= plates->bottom &&
                    std::abs(a.z - lavaHeight) < .26f;
    }
    expect(whole && onPlates, "The glow follows the sides of the plates at their height");
    bool localHeight = true;
    float low = plates->bottom, high = -5;
    for (const auto& t : mesh.triangles())
        if (t.surface == BoardSurface::Lava && t.owner.part == BoardPart::Pit &&
            mesh.pits()[t.owner.index].area == platesIndex && t.normal.z > .9999f)
        {
            const auto [a, b, c] = t.vertices;
            const auto p = (mesh.vertices()[a] + mesh.vertices()[b] + mesh.vertices()[c]) / 3.f;
            low = std::min(low, p.z);
            high = std::max(high, p.z);
            localHeight &= std::abs(mesh.pitLossHeight(glm::vec2(p)) - p.z) < 1e-5f;
        }
    expect(localHeight && high - low > .01f, "Lava contact follows the varying height of individual plates");
    bool level = true;
    for (const auto& pit : mesh.pits())
        if (pit.area != platesIndex)
            level &= !pit.cracks.empty() && std::ranges::all_of(pit.cracks, [](const LavaCrack& crack)
                                                                { return crack.a.z == lavaHeight; });
    expect(level, "The lava of other pits keeps its net of cracks");
}

void checkShading(const LevelDefinition& level)
{
    const BoardDrawing drawing(std::make_shared<BoardMesh>(level));
    const auto& mesh = *drawing.mesh;
    const auto normals = floorShadingNormals(mesh);
    // The floor grid cuts slivers off the sides, where rounding turns the normal a little.
    // Faces that wrongly share their normals are off by .7 or more.
    constexpr float sliver = 1e-4f, rounding = .1f;
    float worst = 0;
    for (const auto& triangle : mesh.triangles())
    {
        const auto [a, b, c] = triangle.vertices;
        const auto p = mesh.vertices()[a], q = mesh.vertices()[b], r = mesh.vertices()[c];
        const bool column = std::ranges::any_of(level.layout.areas, [&](const BoardArea& area)
                                                { return area.material == triangle.material; });
        if (!column || triangle.material == BoardMaterial::Border ||
            triangle.material == BoardMaterial::Hole || triangle.surface == BoardSurface::Lava ||
            glm::length(glm::cross(q - p, r - p)) < sliver)
            continue;
        for (const auto index : triangle.vertices)
            worst = std::max(worst, glm::distance(normals[index], triangle.normal));
    }
    expectNear({{worst, 0, rounding}}, "Light shows sharp edges between the faces of a column");
    // The shader rounds the edge of a top opposite to the first corner of its triangles.
    const auto roundedTop = [&](const BoardMeshTriangle& triangle)
    {
        return triangle.normal.z > .9999f && triangle.surface != BoardSurface::Lava &&
               materialIn(level.layout.materials, triangle.material).solidFinish == SolidFinish::Basalt;
    };
    bool fans = true;
    for (const auto& triangle : mesh.triangles())
        if (roundedTop(triangle))
        {
            const auto [a, b, c] = triangle.vertices;
            const auto apex = mesh.vertices()[a], p = mesh.vertices()[b], q = mesh.vertices()[c];
            const float side = glm::distance(p, q);
            if (side < .01f)
                continue; // Too short to measure a height over it.
            const float height = glm::length(glm::cross(p - apex, q - apex)) / side;
            fans &= height > .2f && height < .36f;
        }
    expect(fans, "The triangles of a top start in its centre");
    bool bare = true;
    for (const auto& batch : drawing.batches)
        if (batch.material == level.layout.areas[wallIndex].material)
            for (std::uint32_t i = 0; i < batch.range.count; ++i)
                bare &= drawing.vertices[batch.range.first + i].surfaceWeight == 0;
    expect(bare, "No grass climbs the foot of a column");
}

void checkPlay(LevelDefinition level)
{
    level.layout.spawn = {-7.1f, 3.5f};
    const auto wall = outlineOf(level.layout, SurfaceLevel::Wall);
    BoardSimulation board(level);
    float nearest = 5;
    for (int i = 0; i < 600; ++i)
    {
        board.step({{1, 0}, 25});
        const glm::vec2 p(board.frame().ball.position);
        for (std::size_t k = 0; k < wall.outline.size(); ++k)
            nearest = std::min(nearest,
                               distanceTo(p, {wall.outline[k], wall.outline[(k + 1) % wall.outline.size()]}));
    }
    expect(std::abs(nearest - ballRadius) < .01f, "The ball touches a wall of columns and does not enter it");

    level.layout.spawn = floorCenter;
    board.reset(level);
    expectEqual(board.frame().floorContact->material, level.layout.areas[floorIndex].material,
                "A ball can start on a column");
    bool supported = true;
    for (int i = 0; i < 1200; ++i)
    {
        const float angle = .01f * float(i);
        board.step({{std::cos(angle), .6f * std::cos(1.3f * angle)}, 15});
        const auto p = board.frame().ball.position;
        supported &= p.z > board.mesh()->floorHeight(glm::vec2(p)) + .5f * ballRadius;
    }
    expect(supported && !board.frame().losses, "The ball rolls over the columns and never through them");

    level.layout.spawn = {.5f, 4};
    board.reset(level);
    for (int i = 0; i < 900 && !board.frame().losses; ++i)
        board.step({{1, 0}, 20});
    expect(board.frame().fall && board.frame().fall->intoLava, "Stones above the lava do not save the ball");

    level.layout.spawn = {1, -7.6f};
    board.reset(level);
    for (int i = 0; i < 900 && !board.frame().losses; ++i)
        board.step({{1, 0}, 20});
    expect(board.frame().fall && board.frame().fall->intoLava, "The ball burns on a plate of lava");
}

std::string problemWith(const CellSpec& cells, std::size_t area, glm::vec2 shift = {0, 0})
{
    auto level = makeColumnLevel();
    auto& layout = level.layout;
    layout.materials[static_cast<std::size_t>(layout.areas[area].material)].fill = cellFill(cells);
    for (auto& corner : layout.areas[area].contours.front())
        corner += shift;
    try
    {
        checkLevel(level);
    }
    catch (const BoardError& error)
    {
        return error.what();
    }
    return "";
}

void checkLimits()
{
    const auto wall = "Material " + std::to_string(defaultMaterials().size()),
               pit = "Material " + std::to_string(defaultMaterials().size() + 1);
    expectEqual(problemWith({.unevenness = .5f}, wallIndex), wall + " is too low for a wall",
                "The ball could hop on a low wall");
    expectEqual(problemWith({.unevenness = .3f}, pitIndex), pit + " rises too close to the floor for a pit",
                "A pit must be deep");
    expectEqual(problemWith({}, wallIndex, {5, 0}), "Area 0 overlaps area 1",
                "Two openings cannot share the floor");
    expectEqual(problemWith({}, wallIndex, {0, 5}), "Area 0 does not fit inside the frame",
                "Columns must stay inside the frame");
    const auto floor = "Material " + std::to_string(defaultMaterials().size() + 2);
    expectEqual(problemWith({.unevenness = 1.3f}, floorIndex), floor + " reaches into the lava",
                "A floor must stay above the lava");
    expectEqual(problemWith({.unevenness = .9f}, floorIndex),
                floor + " rises too close to the wall tops for a floor",
                "A hop from the floor must not clear the walls");
    expectEqual(problemWith({}, floorIndex, {0, 5}), "Area 3 overlaps area 1",
                "A floor cannot reach over a pit");
}
} // namespace

void areaFillChecks()
{
    const auto level = makeColumnLevel();
    const BoardMesh mesh(level);
    checkFootprints(level.layout);
    checkRandomContours();
    checkColumns(mesh, level.layout);
    checkFloor(mesh, level.layout);
    checkSight(mesh);
    checkClosed(mesh, outlineOf(level.layout, SurfaceLevel::Wall), BoardSurface::WallTop);
    checkClosed(mesh, outlineOf(level.layout, SurfaceLevel::Floor), BoardSurface::Floor);
    checkPlates(mesh);
    checkShading(level);
    checkPlay(level);
    checkLimits();

    // Carry on the wall upwards. The columns that were there stay as they are.
    auto longer = level.layout;
    longer.areas[wallIndex].contours.front()[2].y = 8;
    const BoardMesh changed(longer, level.physics.terrain);
    const auto topAt = [](const BoardMesh& board, glm::vec3 p)
    {
        return std::ranges::any_of(board.vertices(),
                                   [&](glm::vec3 v) { return glm::distance(v, p) < 1e-3f; });
    };
    bool kept = true;
    int tops = 0;
    for (const auto& triangle : mesh.triangles())
        if (triangle.surface == BoardSurface::WallTop &&
            triangle.material == longer.areas[wallIndex].material)
        {
            const auto p = mesh.vertices()[triangle.vertices[0]];
            if (p.y > 4)
                continue;
            ++tops;
            kept &= topAt(changed, p);
        }
    expect(kept && tops > 0, "A change in one place of an area does not move its columns elsewhere");
}
} // namespace vt::checks

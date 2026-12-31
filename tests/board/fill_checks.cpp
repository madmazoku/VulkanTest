#include "board_checks.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include "level/builtin_levels.h"
#include "level/validate_level.h"
#include "play/simulation.h"
#include "view/board_drawing.h"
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
constexpr std::size_t wallIndex = 0, pitIndex = 1; // In makeColumnLevel().

AreaOutline outlineOf(const LevelLayout& layout, SurfaceLevel level)
{
    for (const auto& outline : outlinesOf(layout, level))
        if (outline.fill)
            return outline;
    expect(false, "The board needs a filled wall and a filled pit");
    return {};
}

void checkFootprints(const LevelLayout& layout)
{
    for (const auto level : {SurfaceLevel::Pit, SurfaceLevel::Wall})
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
    const auto pit = lipFill()->footprint(layout.areas[pitIndex].contours.front());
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
    expect(cut, "The floor is missing exactly where columns stand");

    const auto wallMaterial = layout.areas[wallIndex].material, pitMaterial = layout.areas[pitIndex].material;
    bool straight = true, inBand = true;
    float low = 5, high = -5;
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
        inBand &= inWall ? z > 1.6f && z <= layout.wallHeight : z < -1.6f;
        if (inWall)
        {
            low = std::min(low, z);
            high = std::max(high, z);
        }
    }
    expect(straight, "Columns have level tops and upright sides from top to bottom");
    expect(inBand && high - low > .1f, "Every column has a height of its own within the band of its level");
}

// Sides and tops leave no gap in the opening of the floor.
void checkClosed(const BoardMesh& mesh, const LevelLayout& layout)
{
    const auto wall = outlineOf(layout, SurfaceLevel::Wall);
    double top = 0;
    glm::dvec3 total(0);
    for (const auto& triangle : mesh.triangles())
        if (triangle.material == layout.areas[wallIndex].material)
        {
            const auto [a, b, c] = triangle.vertices;
            const auto u = mesh.vertices()[a], v = mesh.vertices()[b], w = mesh.vertices()[c];
            const auto area = .5 * glm::dvec3(glm::cross(v - u, w - u));
            total += area;
            if (triangle.surface == BoardSurface::WallTop)
                top += area.z;
        }
    // The vector area of a surface depends only on its edge: here the rim of the floor.
    glm::dvec2 weight(0);
    const auto& outline = wall.outline;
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
        if (!column || triangle.material == BoardMaterial::Border || triangle.surface == BoardSurface::Lava ||
            glm::length(glm::cross(q - p, r - p)) < sliver)
            continue;
        for (const auto index : triangle.vertices)
            worst = std::max(worst, glm::distance(normals[index], triangle.normal));
    }
    expectNear({{worst, 0, rounding}}, "Light shows sharp edges between the faces of a column");
    bool bare = true;
    for (const auto& batch : drawing.batches)
        if (batch.material == level.layout.areas[wallIndex].material)
            for (std::uint32_t i = 0; i < batch.range.count; ++i)
                bare &= drawing.vertices[batch.range.first + i].opacity == 0;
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

    level.layout.spawn = {.5f, 4};
    board.reset(level);
    for (int i = 0; i < 900 && !board.frame().losses; ++i)
        board.step({{1, 0}, 20});
    expect(board.frame().fall && board.frame().fall->intoLava, "Stones above the lava do not save the ball");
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
        validateLevel(level);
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
    expectEqual(problemWith({.height = 1.4f}, wallIndex), wall + " is too low for a wall",
                "The ball could hop on a low wall");
    expectEqual(problemWith({.height = 2.1f}, wallIndex), wall + " is higher than the walls of the board",
                "The camera looks over the walls");
    expectEqual(problemWith({.height = -1}, pitIndex), pit + " rises too close to the floor for a pit",
                "A pit must be deep");
    expectEqual(problemWith({.height = 1.8f}, wallIndex, {5, 0}), "Area 0 overlaps area 1",
                "Two openings cannot share the floor");
    expectEqual(problemWith({.height = 1.8f}, wallIndex, {0, 5}), "Area 0 does not fit inside the frame",
                "Columns must stay inside the frame");
    auto level = makeColumnLevel();
    level.layout.materials[0].fill = cellFill({});
    std::string problem;
    try
    {
        validateLevel(level);
    }
    catch (const BoardError& error)
    {
        problem = error.what();
    }
    expectEqual(problem, "Material 0 covers the floor and cannot build a surface of its own",
                "Shapes at the level of the terrain belong to objects");
}
} // namespace

void areaFillChecks()
{
    const auto level = makeColumnLevel();
    const BoardMesh mesh(level);
    checkFootprints(level.layout);
    checkRandomContours();
    checkColumns(mesh, level.layout);
    checkClosed(mesh, level.layout);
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

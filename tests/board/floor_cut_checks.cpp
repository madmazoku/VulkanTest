#include "board/floor_grid.h"
#include "board_checks.h"
#include "level/board_error.h"
#include "level/contour.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
float contourArea(std::span<const glm::vec2> contour)
{
    float doubled = 0;
    for (std::size_t i = 0; i < contour.size(); ++i)
    {
        const auto a = contour[i], b = contour[(i + 1) % contour.size()];
        doubled += a.x * b.y - a.y * b.x;
    }
    return .5f * doubled;
}
} // namespace

void floorCutChecks()
{
    const std::vector<glm::vec2> corner{{-3.3f, -3.1f}, {-.3f, -3.1f}, {-.3f, -2.1f},
                                        {-1.7f, -2.1f}, {-1.7f, -.1f}, {-3.3f, -.1f}};
    std::vector<glm::vec2> star;
    const auto directions = circleDirections(12);
    for (std::size_t i = 0; i < directions.size(); ++i)
        star.push_back(glm::vec2(1.63f, 1.71f) + (i % 2 ? .7f : 1.9f) * directions[i]);
    expect(contourContains(corner, {-3, -.5f}) && !contourContains(corner, {-1, -1}) &&
               contourContains(star, {1.6f, 1.7f}) && !contourContains(star, {3.4f, 3.4f}),
           "A contour with inward corners tells its inside from its outside");

    std::vector<float> lines;
    for (int i = -10; i <= 10; ++i)
        lines.push_back(.4f * float(i));
    FloorGrid grid(lines, lines);
    const auto cornerCut = grid.cut(corner);
    const auto starCut = grid.cut(star);
    expect(cornerCut.sides.size() == corner.size() + 1 && cornerCut.boundary.size() > corner.size() &&
               starCut.sides.back() == starCut.boundary.size(),
           "A cut keeps every corner and adds the crossings with the grid");

    std::vector<glm::vec3> vertices;
    std::vector<BoardMeshTriangle> triangles;
    MeshBuilder mesh{vertices, triangles, {}};
    grid.fill(mesh);
    float area = 0;
    bool clear = true, upward = true;
    for (const auto& triangle : triangles)
    {
        const auto [i, j, k] = triangle.vertices;
        const auto a = vertices[i], b = vertices[j], c = vertices[k];
        const float size = .5f * glm::length(glm::cross(b - a, c - a));
        area += size;
        upward &= triangle.normal.z > 0;
        const glm::vec2 middle = glm::vec2(a + b + c) / 3.f;
        // Slivers along the boundary can round to either side.
        clear &= size < 1e-4f || (!contourContains(corner, middle) && !contourContains(star, middle));
    }
    expect(clear && upward, "No floor is left inside a cut");
    expectNear({{area, (64 - contourArea(corner) - contourArea(star)), .01}},
               "The floor fills everything around cuts with inward corners");

    std::vector<glm::vec3> nonManifoldVertices;
    std::vector<BoardMeshTriangle> nonManifoldTriangles;
    MeshBuilder nonManifold{nonManifoldVertices, nonManifoldTriangles, {}};
    const glm::vec3 a{0, 0, 0}, b{1, 0, 0};
    nonManifold.triangle(BoardSurface::Floor, a, b, {0, 1, 0});
    nonManifold.triangle(BoardSurface::Floor, b, a, {0, -1, 0});
    nonManifold.triangle(BoardSurface::Floor, a, b, {0, 0, 1});
    bool rejected = false;
    try
    {
        markExposedEdges(nonManifoldVertices, nonManifoldTriangles);
    }
    catch (const BoardError&)
    {
        rejected = true;
    }
    expect(rejected, "An edge shared by three faces cannot silently choose just one adjacent face");
}
} // namespace vt::checks

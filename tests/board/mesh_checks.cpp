#include "board_checks.h"
#include "play/simulation.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <map>
#include <set>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
void checkFloorEdges(const LevelDefinition& stitched)
{
    const BoardMesh stitchedMesh(stitched);
    using FloorEdge = std::pair<std::uint32_t, std::uint32_t>;
    std::map<FloorEdge, int> floorUses;
    std::set<FloorEdge> shaftEdges;
    for (const auto& tri : stitchedMesh.triangles())
    {
        for (int i = 0; i < 3; ++i)
        {
            const FloorEdge edge = std::minmax(tri.vertices[i], tri.vertices[(i + 1) % 3]);
            if (tri.surface == BoardSurface::Floor)
                ++floorUses[edge];
            else if (tri.surface == BoardSurface::Hole)
                shaftEdges.insert(edge);
        }
    }
    bool watertight = true;
    for (const auto& [edge, uses] : floorUses)
    {
        const auto a = stitchedMesh.vertices()[edge.first], b = stitchedMesh.vertices()[edge.second];
        const bool outer = (a.x == b.x && std::abs(a.x) == stitched.layout.halfSize.x) ||
                           (a.y == b.y && std::abs(a.y) == stitched.layout.halfSize.y);
        watertight &= uses == (outer || shaftEdges.contains(edge) ? 1 : 2);
    }
    expect(watertight, "Local floor cuts meet the original grid and the pit rim without T-junctions");
}
} // namespace

void meshChecks()
{
    auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    const auto vertices = mesh.vertices();
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::set<Edge> floorEdges;
    std::set<Edge> lipEdges;
    double floorArea = 0;
    for (const auto& triangle : mesh.triangles())
    {
        const auto& v = triangle.vertices;
        const auto a = vertices[v[0]], b = vertices[v[1]], c = vertices[v[2]];
        if (triangle.surface == BoardSurface::Floor)
        {
            expect(triangle.normal.z > .5f, "The floor triangles face up");
            floorArea += glm::cross(b - a, c - a).z * .5f;
        }
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const auto next = v[(i + 1) % v.size()];
            const Edge edge = std::minmax(v[i], next);
            if (triangle.surface == BoardSurface::Floor)
                floorEdges.insert(edge);
            if (triangle.surface == BoardSurface::Hole && vertices[edge.first].z == 0 &&
                vertices[edge.second].z == 0)
                lipEdges.insert(edge);
        }
    }
    constexpr float sides = 64;
    float expectedArea = 4 * level.layout.halfSize.x * level.layout.halfSize.y;
    for (const auto& hole : level.layout.holes)
    {
        expectedArea -= sides * .5f * std::sin(glm::two_pi<float>() / sides) * hole.radius * hole.radius;
        expect(mesh.candidates({hole.center, 0}, {hole.center, 0}, .03f).empty(),
               "The center of an opening has no floor triangles");
    }
    expectNear({{floorArea, expectedArea, .002}},
               "The floor area excludes exactly the four polygonal openings");
    expect(!lipEdges.empty() &&
               std::includes(floorEdges.begin(), floorEdges.end(), lipEdges.begin(), lipEdges.end()),
           "The floor and bevel share indexed edges around each hole");

    const float radius = ballRadius;
    const auto compareWithBruteForce = [&](glm::vec3 start, glm::vec3 end)
    {
        const auto minimum = glm::min(start, end) - radius;
        const auto maximum = glm::max(start, end) + radius;
        std::vector<std::uint32_t> expected;
        for (std::uint32_t i = 0; i < mesh.triangles().size(); ++i)
        {
            const auto& v = mesh.triangles()[i].vertices;
            bool overlaps = true;
            for (int axis = 0; axis < 3; ++axis)
            {
                const auto corners = {vertices[v[0]][axis], vertices[v[1]][axis], vertices[v[2]][axis]};
                overlaps &= *std::min_element(corners.begin(), corners.end()) <= maximum[axis] &&
                            *std::max_element(corners.begin(), corners.end()) >= minimum[axis];
            }
            if (overlaps)
                expected.push_back(i);
        }
        expect(mesh.candidates(start, end, radius) == expected,
               "Grid queries match the brute force result over the entire swept bounds");
    };
    compareWithBruteForce({-7, -9, .4f}, {7, 9, .4f});
    compareWithBruteForce({-11, 0, 0}, {-7, 0, .1f});
    for (const auto& hole : level.layout.holes)
    {
        compareWithBruteForce({hole.center, .5f}, {hole.center, -3.2f});
        const auto shaft =
            mesh.candidates({hole.center - glm::vec2(hole.radius, 0), lavaHeight - 1.f},
                            {hole.center + glm::vec2(hole.radius, 0), lavaHeight - 1.f}, radius);
        expect(!shaft.empty() && std::all_of(shaft.begin(), shaft.end(), [&](auto i)
                                             { return mesh.triangles()[i].surface == BoardSurface::Hole; }),
               "A query under the board can reach the open throat walls without hitting the floor");
    }

    level.layout.materialRegions = {circleRegion({0, 0}, .9f, BoardMaterial::Gravel),
                                    circleRegion({.6f, 0}, .10f, BoardMaterial::Border)};
    BoardSimulation board(level);
    const auto surface = board.mesh();
    expect(surface->materialAt(BoardSurface::Floor, {0, -.25f, 0}) == BoardMaterial::Gravel &&
               surface->materialAt(BoardSurface::Floor, {0, .25f, 0}) == BoardMaterial::Gravel &&
               surface->materialAt(BoardSurface::Floor, {0, 1, 0}) == BoardMaterial::Lawn &&
               surface->materialAt(BoardSurface::Floor, {.6f, 0, 0}) == BoardMaterial::Border,
           "Circle coverage crosses floor triangle edges and later regions override earlier ones");
    expect(surface->materialAt(BoardSurface::Frame, {0, -.25f, 1}) == BoardMaterial::Border &&
               surface->materialAt(BoardSurface::InnerWall, {0, -.25f, 1}) == BoardMaterial::Border &&
               surface->materialAt(BoardSurface::Hole, {0, -.25f, -1}) == BoardMaterial::Hole,
           "Floor patches do not change the material of walls and shafts");
    board.restartWithPhysics(level.physics);
    expect(board.mesh() == surface, "Replay retains the same CPU and renderer geometry");
    level.layout.holes[0].radius += .05f; // Keep the enlarged rim clear of the start arrow.
    board.reset(level);
    expect(board.mesh() != surface && board.mesh()->matches(level.layout, level.physics.terrain),
           "An altered hole replaces the shared mesh");
}

void floorPatchChecks()
{
    LevelDefinition stitched;
    stitched.physics.terrain = {.4f, 3.2f};
    stitched.layout.holes = {{{-2, -1.1f}, .85f}, {{-.6f, .12f}, .83f}, {{2.1f, 2}, .76f}};
    checkFloorEdges(stitched);
    // A lip vertex lies on the diagonal of a flat cell. A second opening
    // passes just beside a corner, crossing the diagonal and both grid lines.
    stitched.physics.terrain = {};
    stitched.layout.holes = {{{.1f, -.4f}, .5f}, {{-1.7207413f, -1.6956482f}, .870012f}};
    checkFloorEdges(stitched);
    stitched.physics.terrain = {TerrainSettings::maxRelief, TerrainSettings::minScale};
    stitched.layout.holes = {{{-.3f, .1f}, .5f}};
    checkFloorEdges(stitched);
}
} // namespace vt::checks

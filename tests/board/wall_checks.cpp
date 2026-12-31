#include "board_checks.h"
#include "level/altar.h"
#include "play/ball_contacts.h"
#include "play/simulation.h"
#include "view/board_drawing.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <memory>
#include <utility>
#include <vector>

namespace vt::checks
{
void innerWallChecks()
{
    // Exercise a junction and a rounded free end on the actual shared wall mesh.
    LevelDefinition practice;
    practice.layout.areas = {wallArea({{0, -3}, {0, 3}}), wallArea({{0, 0}, {2, 0}})};
    BoardMesh barrier(practice);
    expect(!barrier.wallOutline().empty(), "Inner walls expose a closed footprint");
    BallState kicked;
    kicked.position = {-1, 1, ballRadius};
    kicked.velocity = {9, 0, 0};
    float furthest = kicked.position.x;
    for (int i = 0; i < 45; ++i)
    {
        advanceBall(barrier, practice.physics.ball, kicked, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
        furthest = std::max(furthest, kicked.position.x);
    }
    expect(furthest < -.48f, "A fast ball rebounds from the inner wall");
    for (const auto& tri : barrier.triangles())
        if (tri.surface == BoardSurface::WallTop)
            expect(tri.normal.z > .999f, "Wall crowns share a level top");
}

namespace
{
void wallGardenCoverage(const BoardDrawing& drawing, const LevelLayout& layout)
{
    for (const auto surface : {BoardSurface::Frame, BoardSurface::InnerWall, BoardSurface::WallTop})
    {
        const auto range = drawing.ranges[std::size_t(surface)];
        bool ground = false, transition = false, bare = true;
        for (std::size_t i = range.first; i < range.first + range.count; ++i)
        {
            const auto& vertex = drawing.vertices[i];
            ground |= vertex.opacity == 1;
            transition |= vertex.opacity > 0 && vertex.opacity < 1;
            if (vertex.position.z >= layout.wallHeight - wallCrownRadius || vertex.normal.z <= 0)
                bare &= vertex.opacity == 0;
        }
        expect(range.count && bare && (surface == BoardSurface::WallTop || (ground && transition)),
               "Garden coverage fades up every bank and leaves upright walls and crowns bare");
    }
}

void wallBuriedTerrain(const BoardMesh& mesh)
{
    const auto floorNear = [&](glm::vec2 p)
    {
        const auto nearby = mesh.candidates({p, -1}, {p, 1}, .001f);
        return std::any_of(nearby.begin(), nearby.end(),
                           [&](auto i) { return mesh.triangles()[i].surface == BoardSurface::Floor; });
    };
    expect(!floorNear({.03f, -1.52f}) && floorNear({-.40f, -1.52f}),
           "Buried terrain is removed behind the wall foot while the playable hillside remains");
}

void wallGeometry(const BoardMesh& mesh, const LevelLayout& layout)
{
    const auto shading = floorShadingNormals(mesh);
    bool unit = true, inside = true, vertical = true, smoothToe = true, raisedToe = false, hasBevel = false,
         oriented = true, frameToe = false, frameFace = false, outerFace = false, crisp = true,
         reaches = false;
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::map<Edge, unsigned> uses;
    for (const auto& t : mesh.triangles())
    {
        if (t.vertices[0] < mesh.vertices().size() - mesh.wallNormals().size())
            continue;
        const auto [a, b, c] = t.vertices;
        oriented &= glm::dot(t.normal, shading[a] + shading[b] + shading[c]) >= -.001f;
        for (int k = 0; k < 3; ++k)
        {
            const auto i = t.vertices[k];
            const auto p = mesh.vertices()[i], n = shading[i];
            inside &= glm::all(
                glm::lessThanEqual(glm::abs(glm::vec2(p)), layout.halfSize + boardWallThickness + .00001f));
            if (t.surface == BoardSurface::Frame && p.x < 0 && std::abs(p.y) < 1)
            {
                frameToe |= std::abs(p.x + layout.halfSize.x - wallFillet) < .0001f &&
                            std::abs(p.z + .003f) < .0001f && n.z > .999f;
                frameFace |= std::abs(p.x + layout.halfSize.x) < .0001f && n.x > .999f;
                outerFace |= std::abs(p.x + layout.halfSize.x + boardWallThickness) < .0001f && n.x < -.999f;
            }
            // A wall runs straight into the frame and ends behind its face.
            if (std::abs(p.x) < .5f && std::abs(p.y + layout.halfSize.y - .25f) < .24f)
                crisp &= std::abs(n.z) > .001f || std::min(std::abs(n.x), std::abs(n.y)) < .001f;
            reaches |= t.surface == BoardSurface::InnerWall && p.y < -layout.halfSize.y;
            unit &= std::isfinite(n.z) && std::abs(glm::length(n) - 1) < .001f;
            if (t.surface == BoardSurface::InnerWall && std::abs(p.x + partitionHalfWidth) < .003f &&
                p.y > 1 && p.y < 2.5f && p.z > 0 && p.z < layout.wallHeight - .001f)
                vertical &= std::abs(n.z) < .001f && n.x < -.999f;
            hasBevel |= p.z > layout.wallHeight - wallCrownRadius && p.z < layout.wallHeight && n.z > .1f &&
                        n.z < .999f;
            if (p.y > -2.5f && p.y < -.8f && p.x < 0 && std::abs(p.z - mesh.floorHeight(p) + .003f) < .0001f)
            {
                smoothToe &= glm::distance(n, mesh.floorNormal(p, shading)) < .001f;
                raisedToe |= p.z > .05f;
            }
            ++uses[std::minmax(i, t.vertices[(k + 1) % 3])];
        }
    }
    bool sealed = true;
    for (auto [edge, count] : uses)
    {
        if (count == 2)
            continue;
        const auto a = mesh.vertices()[edge.first], b = mesh.vertices()[edge.second];
        const bool boundary = a.z == -.8f && b.z == a.z;
        const bool toe = std::abs(a.z - mesh.floorHeight(a) + .003f) < .0001f &&
                         std::abs(b.z - mesh.floorHeight(b) + .003f) < .0001f;
        sealed &= count == 1 && (boundary || toe);
    }
    expect(inside && sealed, "The frame and the walls are closed from the toe to the crown");
    expect(frameToe && frameFace && outerFace && boardWallThickness > 2 * partitionHalfWidth,
           "The thicker frame extends outwards and curves into the floor at the original inner face");
    expect(crisp && reaches, "A wall meets the frame edge to edge, without a rounded corner");
    expect(unit && hasBevel && vertical,
           "Rounded shoulders use unit lighting normals and leave the vertical face flat");
    expect(raisedToe && smoothToe,
           "The wall toe follows a start hill at zero background relief and matches its shading");
    expect(oriented, "Caps, junctions and rounded profile faces point outwards");
}

void wallJunctionCollision(const BoardMesh& mesh, const LevelDefinition& level)
{
    // Roll against the south face into its T junction.
    BallState ball;
    ball.position = {-3, -level.layout.halfSize.y + ballRadius, ballRadius};
    ball.velocity = {4, 0, 0};
    ball.angularVelocity = {0, 4 / ballRadius, 0};
    float nearest = ball.position.x;
    bool supported = true, rebounded = false;
    for (int tick = 0; tick < 120; ++tick)
    {
        const auto contacts =
            advanceBall(mesh, level.physics.ball, ball, {0, -1, -9.81f}, BoardSimulation::stepSeconds);
        nearest = std::max(nearest, ball.position.x);
        if (contacts.impactImpulse > 0)
        {
            // Spin can lift the ball on rebound. The upright face must turn it back.
            rebounded = ball.velocity.x < 0 && ball.velocity.z < std::abs(ball.velocity.x);
            break;
        }
        supported &= std::abs(ball.position.z - ballRadius) < .001f &&
                     ball.position.y >= -level.layout.halfSize.y + ballRadius - .001f;
    }
    expect(supported && rebounded && nearest > -partitionHalfWidth - ballRadius - .15f &&
               nearest <= -partitionHalfWidth - ballRadius + .001f,
           "The ball reaches the joint without snagging, hopping or crossing either wall");
}
} // namespace

void wallProfileChecks()
{
    LevelDefinition level;
    // No playable level puts a hill under a wall. Here it makes the wall toe climb.
    level.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-.55f, -1.5f), .96f, .32f)};
    level.layout.areas = {wallArea({{0, -level.layout.halfSize.y - 2}, {0, 3}}), wallArea({{0, 0}, {2, 0}}),
                          wallArea({{1, 3}, {3, level.layout.halfSize.y}})};
    const BoardDrawing drawing(std::make_shared<BoardMesh>(level));
    const auto& mesh = *drawing.mesh;
    wallGardenCoverage(drawing, level.layout);
    wallBuriedTerrain(mesh);
    wallGeometry(mesh, level.layout);
    wallJunctionCollision(mesh, level);
}

namespace
{
float outlineLength(const BoardMesh& mesh)
{
    float length = 0;
    for (const auto& edge : mesh.wallOutline())
        if (glm::all(glm::lessThan(glm::abs(.5f * (edge.a + edge.b)), glm::vec2(7))))
            length += glm::distance(edge.a, edge.b);
    return length;
}

double topArea(const BoardMesh& mesh, BoardMaterial material)
{
    double area = 0;
    for (const auto& t : mesh.triangles())
    {
        const auto [a, b, c] = t.vertices;
        const auto u = mesh.vertices()[a], v = mesh.vertices()[b], w = mesh.vertices()[c];
        if (t.surface == BoardSurface::WallTop && t.material == material)
            area += .5 * glm::length(glm::cross(v - u, w - u));
    }
    return area;
}
} // namespace

void wallJointChecks()
{
    // A cross of two bars, 6 by 2 metres each.
    const std::vector<glm::vec2> flat{{-3, -1}, {3, -1}, {3, 1}, {-3, 1}},
        tall{{-1, -3}, {1, -3}, {1, 3}, {-1, 3}};
    LevelDefinition level;
    level.layout.halfSize = {8, 8};
    level.layout.spawn = {-6, -6};
    const auto second = static_cast<BoardMaterial>(level.layout.materials.size());
    level.layout.materials.push_back(materialIn(level.layout.materials, BoardMaterial::Border));
    const auto build = [&](BoardMaterial first, BoardMaterial last)
    {
        level.layout.areas = {BoardArea{first, {flat}}, BoardArea{last, {tall}}};
        return BoardMesh(level);
    };
    const auto one = build(BoardMaterial::Border, BoardMaterial::Border);
    const auto two = build(BoardMaterial::Border, second);
    constexpr double crown = wallCrownRadius,
                     end = 1 - (crown - .01); // Of the flat bar, beyond the tall one.
    const double tallTop = (2 - 2 * crown) * (6 - 2 * crown), sideTop = (2 - 2 * crown) * (3 - crown - end);
    expectNear({{topArea(one, BoardMaterial::Border), tallTop + (2 - 2 * crown) * 4, .1},
                {topArea(two, second), tallTop, .05},
                {topArea(two, BoardMaterial::Border), 2 * sideTop, .1},
                {outlineLength(one), 24, .6},
                {outlineLength(two), 24, .6}},
               "The later wall covers the earlier one and together they keep the outline of one wall");
    bool apart = true;
    for (const auto& edge : two.wallOutline())
        apart &= glm::any(glm::greaterThan(glm::abs(.5f * (edge.a + edge.b)), glm::vec2(.98f)));
    expect(apart, "No outline remains inside the joint");

    // The same bar in another material hides the first one completely.
    level.layout.areas = {BoardArea{BoardMaterial::Border, {flat}}, BoardArea{second, {flat}}};
    expectNear({{topArea(BoardMesh(level), BoardMaterial::Border), 0, 1e-6}},
               "A wall painted over leaves no slivers");
}

void wallOverPitChecks()
{
    // The wall hides the far edge of the pit, and its face rises straight out of the lava.
    constexpr float pitRadius = 1.4f, wallY = 1.15f, face = wallY - partitionHalfWidth;
    LevelDefinition level;
    level.physics.terrain.relief = .4f;
    level.layout.halfSize = {6, 6};
    level.layout.spawn = {-3, .3f};
    level.layout.areas = {circularPit({0, 0}, pitRadius), wallArea({{-3, wallY}, {3, wallY}})};
    const BoardMesh mesh(level);
    bool open = true, deep = false, banked = false;
    const auto first = mesh.firstWallVertex();
    for (auto i = first; i < first + mesh.wallNormals().size(); ++i)
    {
        const auto p = mesh.vertices()[i];
        if (p.z > .5f)
            continue;
        const float fromCenter = glm::length(glm::vec2(p));
        if (fromCenter < pitRadius - throatInset - .01f)
        {
            open &= p.y > face - .01f;
            deep |= p.z == -shaftDepth;
        }
        // The bank keeps its width up to the edge of the shaft.
        banked |= fromCenter < pitRadius - throatInset + .02f && p.y < face - .1f;
        expect(std::isfinite(mesh.wallNormals()[i - first].z),
               "The bank at the edge of a pit has valid normals");
    }
    expect(open && deep, "No ground hangs over the shaft and the wall goes down below the lava");
    expect(banked, "The ground is rounded towards the wall up to the edge of the pit");

    // Level ground, because a slope that rises towards a wall can hold the ball there.
    level.physics.terrain.relief = 0;
    BoardSimulation board(level);
    float nearest = -1;
    for (int i = 0; i < 600 && !board.frame().fall; ++i)
    {
        board.step({{1, .1f}, 20});
        nearest = std::max(nearest, board.frame().ball.position.y);
    }
    expectNear({{nearest, face - ballRadius, .01}}, "The ball rolls along the wall");
    expect(board.frame().fall && board.frame().fall->intoLava, "The ball falls into the pit under the wall");
}

void wallShapeChecks()
{
    // A block with an inward corner, much thicker than a partition.
    const std::vector<glm::vec2> block{{-2, -2}, {3, -2}, {3, 0}, {0, 0}, {0, 2.5f}, {-2, 2.5f}};
    LevelDefinition level;
    level.layout.halfSize = {8, 8};
    level.layout.spawn = {-5, 0};
    // The pit only makes the flat floor finer than two triangles.
    level.layout.areas = {BoardArea{BoardMaterial::Border, {block}}, circularPit({5, 5}, .8f)};
    BoardSimulation board(level);
    const auto& mesh = *board.mesh();
    float farthest = 0, length = 0;
    for (const auto& edge : mesh.wallOutline())
    {
        const auto middle = .5f * (edge.a + edge.b);
        if (glm::any(glm::greaterThan(glm::abs(middle), glm::vec2(7))))
            continue;
        float distance = 100;
        for (std::size_t i = 0; i < block.size(); ++i)
            distance = std::min(distance, distanceTo(middle, {block[i], block[(i + 1) % block.size()]}));
        farthest = std::max(farthest, distance);
        length += glm::distance(edge.a, edge.b);
    }
    expect(farthest < .06f && std::abs(length - 19) < .5f,
           "The upright faces follow the contour of the wall");
    expect(!mesh.floorHeightAt({-1, -1}) && !mesh.floorHeightAt({-1, 1}) && mesh.floorHeightAt({1, 1}),
           "Only the floor under the wall is removed");
    double crown = 0;
    for (const auto& t : mesh.triangles())
    {
        const auto [a, b, c] = t.vertices;
        const auto u = mesh.vertices()[a], v = mesh.vertices()[b], w = mesh.vertices()[c];
        if (t.surface == BoardSurface::WallTop && glm::length(glm::vec2(u)) < 5)
            crown += .5 * glm::length(glm::cross(v - u, w - u));
    }
    expect(std::abs(crown - (15 - 19 * wallCrownRadius)) < .2, "The crown covers the whole block");

    float furthest = -5;
    for (int i = 0; i < 600; ++i)
    {
        board.step({{1, 0}, 25});
        furthest = std::max(furthest, board.frame().ball.position.x);
    }
    expect(std::abs(furthest + 2 + ballRadius) < .05f, "The ball stops at the face of the block");
}
} // namespace vt::checks

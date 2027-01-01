#include "board_checks.h"
#include "check/level_check.h"
#include "level/board_error.h"
#include "play/simulation.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <string>
#include <vector>

namespace vt::checks
{
namespace
{
constexpr float middleRadius = 1.6f, bend = .45f;

// An oval squeezed in the middle.
std::vector<glm::vec2> bentContour(glm::vec2 center)
{
    std::vector<glm::vec2> contour;
    for (const auto direction : circleDirections(48))
    {
        const float cosTwice = direction.x * direction.x - direction.y * direction.y;
        contour.push_back(center + (middleRadius + bend * cosTwice) * direction);
    }
    return contour;
}

float distanceToOutline(const Pit& pit, glm::vec2 p)
{
    float nearest = 100;
    for (std::size_t i = 0; i < pit.outline.size(); ++i)
        nearest =
            std::min(nearest, distanceTo(p, {pit.outline[i], pit.outline[(i + 1) % pit.outline.size()]}));
    return nearest;
}

void checkBentMesh(const LevelDefinition& level)
{
    const BoardMesh mesh(level);
    expectEqual(mesh.pits().size(), std::size_t(2), "Every contour of an area is a pit of its own");
    const auto nearest = [&](glm::vec2 p)
    { return std::min(distanceToOutline(mesh.pits()[0], p), distanceToOutline(mesh.pits()[1], p)); };
    const auto inside = [&](glm::vec2 p)
    { return std::ranges::any_of(mesh.pits(), [&](const Pit& pit) { return pit.contains(p); }); };
    bool sameInset = true;
    int throatPoints = 0;
    for (const auto& triangle : mesh.triangles())
        if (triangle.surface == BoardSurface::Hole)
            for (const auto index : triangle.vertices)
            {
                const auto v = mesh.vertices()[index];
                if (v.z > -holeBevelDepth)
                    continue;
                ++throatPoints;
                sameInset &= inside(glm::vec2(v)) && std::abs(nearest(glm::vec2(v)) - throatInset) < .002f;
            }
    expect(throatPoints > 200 && sameInset, "The upright walls keep one distance from the edge all around");
    bool cut = true;
    for (int y = -70; y <= 70; ++y)
        for (int x = -70; x <= 70; ++x)
        {
            const auto p = .1f * glm::vec2(x, y) + glm::vec2(.013f, .017f);
            if (nearest(p) > .01f)
                cut &= mesh.floorHeightAt(p).has_value() != inside(p);
        }
    expect(cut, "The floor is missing exactly inside the contours");
}
} // namespace

LevelDefinition makeBentPitLevel()
{
    LevelDefinition level;
    level.layout.halfSize = {8, 8};
    level.layout.spawn = {-4, 0};
    auto clockwise = bentContour({3.5f, 4});
    std::reverse(clockwise.begin(), clockwise.end());
    level.layout.areas = {BoardArea{BoardMaterial::Hole, {bentContour({0, 0}), clockwise}}};
    return level;
}

void pitShapeChecks()
{
    const auto level = makeBentPitLevel();
    const auto pits = pitsOf(level.layout);
    const float radius = std::sqrt(middleRadius * middleRadius + .5f * bend * bend);
    for (const auto& pit : pits)
    {
        expect(contourArea(pit.outline) > 0, "The outline of a pit runs counterclockwise");
        expectNear({{pit.radius, radius, .02f}}, "The disk of a pit has the same area");
    }
    expectNear({{pits[0].center.x, 0, .001f}, {pits[1].center.x, 3.5f, .001f}, {pits[1].center.y, 4, .001f}},
               "The disk of a pit stands in its centre of mass");
    checkBentMesh(level);

    BoardSimulation board(level);
    for (int i = 0; i < 600 && !board.frame().fall; ++i)
        board.step({{1, 0}, 20});
    expect(board.frame().fall && board.frame().fall->intoLava, "The ball falls into a pit of any shape");

    auto narrow = level;
    // Two rooms with a corridor between them. At a mere waist the ball would slide to one side.
    narrow.layout.areas = {BoardArea{BoardMaterial::Hole,
                                     {{{-3, -1},
                                       {-1, -1},
                                       {-1, -.4f},
                                       {1, -.4f},
                                       {1, -1},
                                       {3, -1},
                                       {3, 1},
                                       {1, 1},
                                       {1, .4f},
                                       {-1, .4f},
                                       {-1, 1},
                                       {-3, 1}}}}};
    std::string problem;
    try
    {
        checkLevel(narrow);
    }
    catch (const BoardError& error)
    {
        problem = error.what();
    }
    expectEqual(problem, "Area 0 is too narrow for the ball", "The ball would get stuck in a narrow neck");
}
} // namespace vt::checks

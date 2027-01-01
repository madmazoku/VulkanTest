#include "level/builtin_levels.h"
#include "level/contour.h"
#include "play/ball_contacts.h"
#include "play_checks.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
// The planter stands in the middle with its bay towards -X and its tip towards +X.
LevelDefinition planterLevel(glm::vec2 spawn)
{
    auto level = makePlanterLevel();
    level.physics.terrain.relief = 0;
    level.layout.spawn = spawn;
    return level;
}

void bayChecks()
{
    BoardSimulation run(planterLevel({-3.4f, 0}));
    float farthest = -10;
    for (int i = 0; i < 480; ++i)
    {
        run.step({{1, 0}, run.frame().ball.position.x < -2 ? 10.f : 0.f});
        farthest = std::max(farthest, run.frame().ball.position.x);
    }
    expect(farthest > -1 && farthest < -.6f, "The ball rolls deep into the wide bay and stops at the kerb");
}

void slitChecks()
{
    const auto level = planterLevel({-3.4f, 0});
    const auto& planter = *level.layout.objects[0];
    for (const float side : {-1.f, 1.f})
    {
        const glm::vec2 inside{.03f, .8f * side};
        expect(!planter.occupies(inside) && planter.overlapsFloor(FloorArea::disc(inside, .5f * ballRadius)),
               "A slit cuts into the leaf and is too narrow for the ball");
    }
}

void hopChecks()
{
    BoardSimulation run(planterLevel({-.1f, 3.4f}));
    const auto& planter = *run.level().layout.objects[0];
    for (int i = 0; i < 600 && run.frame().ball.position.y > 1.9f; ++i)
        run.step({{0, -1}, 25});
    run.step({{}, 0, {}, run.hopSpeed()});
    bool landed = false;
    for (int i = 0; i < 240 && !landed; ++i)
    {
        run.step({});
        const auto& ball = run.frame().ball;
        landed = run.frame().floorContact && planter.occupies(glm::vec2(ball.position));
    }
    const float soil = run.mesh()->floorHeight({0, 0});
    expect(landed && soil > .2f && std::abs(run.frame().ball.position.z - soil - ballRadius) < .02f,
           "A hop carries the ball over the kerb onto the soil");
    run.step({{}, 0, {}, run.hopSpeed()});
    run.step({});
    expect(!run.frame().floorContact && run.frame().ball.velocity.z > 1,
           "The ball can hop off the soil again");
}

// The gravel of this level goes up to the kerb and continues nowhere inside.
void groundChecks()
{
    const auto level = makePlanterLevel();
    const BoardMesh mesh(level);
    const auto& planter = *level.layout.objects[0];
    const auto& gravel = level.layout.areas[0];
    constexpr float border = .1f; // The map may shift a border a little. The kerb hides it there.
    int inside = 0, outside = 0;
    bool lawn = true, kept = true;
    for (float y = -2.6f; y < 0; y += .05f)
        for (float x = -1; x < 1.6f; x += .05f)
        {
            const glm::vec2 p{x, y};
            const auto& edge = planter.seat().rim.outline;
            if (!contourContains(gravel.contours[0], p) ||
                glm::distance(p, nearestOnContour(gravel.contours[0], p)) < border ||
                glm::distance(p, nearestOnContour(edge, p)) < border)
                continue;
            const auto material = mesh.floorMaterialAt({p, 0});
            if (planter.occupies(p))
            {
                ++inside;
                lawn &= material == BoardMaterial::Lawn && planter.materialAt(p) == material;
            }
            else
            {
                ++outside;
                kept &= material == BoardMaterial::Gravel;
            }
        }
    expect(inside > 100 && lawn, "The ground of a planter covers the gravel up to its kerb");
    expect(outside > 100 && kept, "The gravel around a planter stays");
}

// Without floor under it the ball cannot hop, so a tilt must free it from any place between the bodies.
void noTrapChecks()
{
    const auto level = planterLevel({-3.4f, 0});
    const BoardMesh mesh(level);
    const auto& planter = *level.layout.objects[0];
    // Whether the ball touches the floor within this time. It moves on from where it was.
    const auto lands = [&](BallState& ball, glm::vec2 tilt, float seconds)
    {
        constexpr float dt = BoardSimulation::stepSeconds;
        const glm::vec3 gravity = 9.81f * glm::normalize(glm::vec3(tilt, -1));
        for (int i = 0; i < int(seconds / dt); ++i)
            if (advanceBall(mesh, level.physics.ball, ball, gravity, dt).floor)
                return true;
        return false;
    };
    constexpr float spacing = .15f, slope = .18f; // About 10 degrees.
    int places = 0, trapped = 0;
    for (float y = -1.05f; y < 1.1f; y += spacing)
        for (float x = -1.25f; x < 1.6f; x += spacing)
        {
            if (!planter.occupies({x, y}))
                continue;
            ++places;
            BallState resting;
            resting.position = {x, y, 1.9f};
            if (lands(resting, {}, 2))
                continue;
            const auto frees = [&](glm::vec2 direction)
            {
                auto ball = resting;
                return lands(ball, slope * direction, 4);
            };
            const std::array<glm::vec2, 4> directions{{{1, 0}, {0, 1}, {-1, 0}, {0, -1}}};
            if (std::ranges::none_of(directions, frees))
            {
                ++trapped;
                std::printf("Trapped over %.2f %.2f at %.3f %.3f %.3f\n", x, y, resting.position.x,
                            resting.position.y, resting.position.z);
            }
        }
    expect(places > 100, "The ball is dropped all over the planter");
    expectEqual(trapped, 0, "A tilt frees the ball wherever it comes to rest on a planter");
}
} // namespace

void planterChecks()
{
    bayChecks();
    slitChecks();
    hopChecks();
    groundChecks();
    noTrapChecks();
    const auto planter = makePlanterLevel().layout.objects[0];
    expect(!planter->behavior() && !planter->altar() && planter->bodies().size() == 6,
           "A planter only stands there: the bedding and two kinds of kerbstones, a vase, leaves and petals");
    const auto solid = [&](std::size_t body)
    { return !planter->bodies()[body].shape->solid.triangles.empty(); };
    expect(solid(0) && !solid(1) && !solid(2) && solid(3) && !solid(4) && !solid(5),
           "The kerb is one piece for the ball, and it rolls through the plants");
}
} // namespace vt::checks

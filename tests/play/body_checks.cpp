#include "level/builtin_levels.h"
#include "play/ball_contacts.h"
#include "play/run_events.h"
#include "play_checks.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
constexpr std::size_t lowStand = 0, tallStand = 1; // In makeBodyLevel().

LevelDefinition flatBodyLevel()
{
    auto level = makeBodyLevel();
    level.physics.terrain.relief = 0;
    return level;
}

struct Crossing
{
    bool struck = false; // The ball has hit the body of the expected object.
    float farthest = -1e3f;
};

// Rolls the ball from the left along the line through a stand, with or without a hop in front of it.
Crossing rollAt(std::size_t stand, bool hop)
{
    auto level = flatBodyLevel();
    const auto center = level.layout.objects[stand]->seat().center;
    level.layout.spawn = center - glm::vec2(3.4f, 0);
    BoardSimulation run(level);
    constexpr float takeoff = -1.4f; // From the centre of the stand.
    for (int i = 0; i < 600 && run.frame().ball.position.x < takeoff; ++i)
        run.step({{1, 0}, 25});
    Crossing crossing;
    for (int i = 0; i < 240; ++i)
    {
        const auto events = run.step({{}, 0, {}, hop && i == 0 ? run.hopSpeed() : 0.f});
        events.each<BallImpact>(
            [&](const BallImpact& impact)
            {
                crossing.struck |= impact.target.surface == BoardSurface::Body &&
                                   impact.target.owner == MeshOwner{BoardPart::Object, std::uint32_t(stand)};
            });
        crossing.farthest = std::max(crossing.farthest, run.frame().ball.position.x);
    }
    return crossing;
}

void restingOnTopChecks()
{
    const auto level = flatBodyLevel();
    const BoardMesh mesh(level);
    const auto& body = mesh.bodies()[tallStand];
    constexpr float top = 1.2f;
    BallState ball;
    ball.position = {body.foot.x + .05f, body.foot.y, top + ballRadius + .3f};
    bool struck = false, onFloor = false;
    for (int i = 0; i < 480; ++i)
    {
        const auto contacts =
            advanceBall(mesh, level.physics.ball, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
        struck |= contacts.impactImpulse > 0 && contacts.impactTarget.surface == BoardSurface::Body;
        onFloor |= contacts.floor.has_value();
    }
    expect(struck && !onFloor && std::abs(ball.position.z - top - ballRadius) < .001f &&
               glm::length(ball.velocity) < .01f,
           "A ball dropped on a body comes to rest on its top, which is not floor");
}
} // namespace

void bodyContactChecks()
{
    const auto low = rollAt(lowStand, false), lowHop = rollAt(lowStand, true),
               tall = rollAt(tallStand, false), tallHop = rollAt(tallStand, true);
    expect(low.struck, "A rolling ball runs into a low body");
    expect(!lowHop.struck && lowHop.farthest > 1,
           "A hop carries the ball over a low body without touching it");
    expect(tall.struck && tallHop.struck && tall.farthest < 0 && tallHop.farthest < 0,
           "A tall body stops the ball, hopping or not");
    restingOnTopChecks();

    auto wideLevel = flatBodyLevel();
    const glm::vec2 cylinder[] = {{0, -.15f}, {.65f, -.15f}, {.65f, 1.2f}, {0, 1.2f}};
    const auto solid = revolve(cylinder, 32);
    const auto shape = std::make_shared<const BodyShape>(BodyShape{solid, solid});
    wideLevel.layout.objects = {std::make_shared<const BoardObject>(
        ObjectDesign{.seat = roundSeat({0, 0}, 1.2f), .bodies = {{shape, {}, BoardMaterial::Stone}}})};
    const BoardMesh wide(wideLevel);
    expect(!wide.respawnPosition({0, 0}) && wide.respawnPosition({.77f, .77f}),
           "Respawn checks enclosed spheres and the real body surface");
    const BoardMesh mesh(makeBodyLevel());
    for (const auto& body : mesh.bodies())
    {
        const glm::vec2 foot(body.foot);
        expectNear({{mesh.floorHeight(foot), body.foot.z, .0001}}, "A body stands on its slab on any relief");
        expect(!mesh.respawnPosition(foot) && !mesh.respawnPosition(foot + glm::vec2(.6f, 0)) &&
                   mesh.respawnPosition(foot + glm::vec2(1, 0)),
               "The ball never respawns inside a body");
    }
}
} // namespace vt::checks

#include "play/ball_contacts.h"
#include "play_checks.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <glm/geometric.hpp>
#include <optional>
#include <vector>

namespace vt::checks
{
namespace
{
constexpr float dt = BoardSimulation::stepSeconds;
constexpr glm::vec3 gravity{0, 0, -9.81f};

// A flat board with a gravel circle on one side.
LevelDefinition contactLevel()
{
    LevelDefinition level;
    level.layout.halfSize = {12, 6};
    level.layout.areas = {circleArea({0, 2}, 3, BoardMaterial::Gravel)};
    return level;
}

BallState rolling(glm::vec3 position, glm::vec3 velocity)
{
    BallState ball;
    ball.position = position;
    ball.velocity = velocity;
    ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), velocity) / ballRadius;
    return ball;
}
} // namespace

void spinDecayChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    // A wall can impart English to the ball. On level ground either spin direction
    // must decay under load even when the contact point has no linear slip.
    for (float sign : {-1.f, 1.f})
    {
        BallState top;
        top.position = {0, -4, ballRadius};
        top.angularVelocity.z = sign * 8.f;
        bool dissipative = true;
        int stopped = 0;
        for (int tick = 1; tick <= 600; ++tick)
        {
            const float before = sign * top.angularVelocity.z;
            advanceBall(plane, level.physics.ball, top, gravity, dt);
            const float after = sign * top.angularVelocity.z;
            dissipative &= after >= 0 && after <= before && (tick != 1 || (after > 0 && after < before));
            if (after == 0)
            {
                stopped = tick;
                break;
            }
        }
        if (sign > 0 && stopped > 0)
            std::printf("Pure spin baseline (8 rad/s, smooth floor): %.3f s to rest\n", stopped * dt);
        expect(dissipative && stopped > 1 && glm::length(top.velocity) < 1e-5f &&
                   glm::distance(glm::vec2(top.position), glm::vec2(0, -4)) < 1e-5f,
               "Pure contact spin dissipates gradually without drift or reversal");
    }
    {
        auto frictionless = level;
        frictionless.physics.ball.material = {0, 0, 0, 0};
        frictionless.layout.materials[0].contact = {0, 0, 0, 0};
        const BoardMesh ice(frictionless);
        BallState top;
        top.position = {0, -4, ballRadius};
        top.angularVelocity.z = 8;
        for (int tick = 0; tick < 120; ++tick)
            advanceBall(ice, frictionless.physics.ball, top, gravity, dt);
        expectEqual(top.angularVelocity.z, 8.f, "A frictionless contact conserves normal spin");
    }
}

void slidingChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    // Start on the floor without spin, so slip and translation are initially independent.
    BallState sliding;
    sliding.position = {-4, -2, ballRadius};
    sliding.velocity = {2, 0, 0};
    advanceBall(plane, level.physics.ball, sliding, gravity, dt);
    expect(sliding.velocity.x > 1.8f && sliding.angularVelocity.y > 0 &&
               sliding.angularVelocity.y * ballRadius < .1f,
           "Kinetic friction spins the sphere up gradually");
    for (int i = 0; i < 100; ++i)
        advanceBall(plane, level.physics.ball, sliding, gravity, dt);
    expect(sliding.velocity.x > .5f &&
               std::abs(sliding.velocity.x - sliding.angularVelocity.y * ballRadius) < 1e-4f,
           "Sliding converges to rolling at the contact point");
}

void floorMaterialChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    auto floorBall = rolling({-1, -3, ballRadius}, {1, 0, 0});
    auto gripBall = rolling({-1, 2, ballRadius}, {1, 0, 0});
    std::optional<FloorContact> floor, grip;
    for (int i = 0; i < 120; ++i)
    {
        floor = advanceBall(plane, level.physics.ball, floorBall, gravity, dt).floor;
        grip = advanceBall(plane, level.physics.ball, gripBall, gravity, dt).floor;
    }
    expect(floor && grip && floor->material == BoardMaterial::Lawn &&
               grip->material == BoardMaterial::Gravel &&
               std::abs(floor->tangentialSpeed - floorBall.velocity.x) < 1e-5f &&
               std::abs(grip->tangentialSpeed - gripBall.velocity.x) < 1e-5f,
           "Floor contact reports the actual finish and speed along its surface");
    expect(gripBall.velocity.x + .2f < floorBall.velocity.x, "The same ball slows more on gravel");
    const auto pair = combineMaterials(level.physics.ball.material,
                                       materialIn(level.layout.materials, BoardMaterial::Border).contact);
    const auto reverse = combineMaterials(materialIn(level.layout.materials, BoardMaterial::Border).contact,
                                          level.physics.ball.material);
    expect(std::abs(pair.restitution - .38f) < 1e-6f && pair.staticFriction == reverse.staticFriction &&
               pair.slidingFriction == reverse.slidingFriction && pair.restitution == reverse.restitution &&
               pair.rollingResistance == reverse.rollingResistance,
           "Contact material mixing is symmetric and preserves the baseline wall restitution");

    // Roll through a blob with a clearing in the middle.
    const auto mixed = makeMaterialLevel();
    BoardSimulation ride(mixed);
    std::vector<BoardMaterial> crossed;
    for (int i = 0; i < 600 && ride.frame().ball.position.x < 4; ++i)
    {
        steps(ride, 1, {1, 0});
        const auto& contact = ride.frame().floorContact;
        if (contact && (crossed.empty() || crossed.back() != contact->material))
            crossed.push_back(contact->material);
    }
    const auto lawn = BoardMaterial::Lawn, basalt = mixed.layout.areas[0].material;
    expect(std::size_t(basalt) >= defaultMaterials().size() &&
               crossed == std::vector{lawn, basalt, lawn, basalt, lawn},
           "The ball feels an added material exactly inside its contours");
}

void wallOnSlopeChecks()
{
    // Press the ball against a long wall on steep ground and let it roll along.
    constexpr int seeds = 24;
    int longest = 0, held = 0, touched = 0;
    for (std::uint32_t seed = 0; seed < std::uint32_t(seeds); ++seed)
    {
        LevelDefinition level;
        level.physics.terrain.relief = TerrainSettings::maxRelief;
        level.layout.halfSize = {6, 6};
        level.layout.floorPatternSeed = seed;
        level.layout.areas = {wallArea({{-5, 1.15f}, {5, 1.15f}})};
        const BoardMesh mesh(level);
        const glm::vec2 start(-4, .4f);
        auto ball = rolling({start, mesh.floorHeight(start) + ballRadius + .02f}, {});
        int run = 0;
        bool met = false;
        for (int tick = 0; tick < 240 && ball.position.x < 4; ++tick)
        {
            const auto before = ball.position;
            const auto contacts = advanceBall(mesh, level.physics.ball, ball, {3.8f, 1.4f, -9}, dt);
            met |= contacts.impactTarget.surface == BoardSurface::InnerWall && contacts.impactImpulse > 0;
            // The ball has speed but does not move.
            const float speed = glm::length(ball.velocity);
            const bool stands = speed > .3f && glm::distance(before, ball.position) < .25f * speed * dt;
            run = stands ? run + 1 : 0;
            held += stands;
            longest = std::max(longest, run);
        }
        touched += met;
    }
    std::printf("Held at a wall on a slope: %d steps, at most %d in a row, %d of %d walls hit\n", held,
                longest, touched, seeds);
    expect(touched > seeds / 2, "The ball reaches the wall");
    expectNear({{double(longest), 0, 2}}, "A wall on a slope does not hold the ball");
}

void wallImpactChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    const auto pair = combineMaterials(level.physics.ball.material,
                                       materialIn(level.layout.materials, BoardMaterial::Border).contact);
    // Hit the wall obliquely in one step, then integrate the remaining fraction on the rebound.
    auto impact = rolling({10, 0, .42f}, {430, 7, 0});
    impact.angularVelocity = {0, 0, 2};
    const auto kineticEnergy = [&](const BallState& body)
    {
        const float inertia =
            level.physics.ball.mass * level.physics.ball.inertiaRatio * ballRadius * ballRadius;
        return .5f * (level.physics.ball.mass * glm::dot(body.velocity, body.velocity) +
                      inertia * glm::dot(body.angularVelocity, body.angularVelocity));
    };
    const float energyBeforeImpact = kineticEnergy(impact);
    advanceBall(plane, level.physics.ball, impact, {}, dt);
    expect(kineticEnergy(impact) <= energyBeforeImpact && std::abs(impact.angularVelocity.z - 2.f) > .1f,
           "A glancing wall impact transfers spin without gaining kinetic energy");
    expect(impact.velocity.x < -100 && impact.velocity.y > 0 && impact.position.x < 11.2f,
           "A fast oblique hit resolves before the wall and advances the residual time");
    const auto wallImpact = [&](const LevelDefinition& settings, glm::vec3 velocity)
    {
        auto ball = rolling({level.layout.halfSize.x - ballRadius - .001f, 0, .42f}, velocity);
        return advanceBall(plane, settings.physics.ball, ball, {}, dt).impactImpulse;
    };
    const float headOn = wallImpact(level, {4, 0, 0});
    const float glancing = wallImpact(level, {1, std::sqrt(15.f), 0});
    expectNear(
        {{headOn, level.physics.ball.mass * 4 * (1 + pair.restitution), 1e-5}, {4 * glancing, headOn, 1e-5}},
        "At equal speed, wall impact impulse follows the normal velocity");
    auto heavier = level;
    heavier.physics.ball.mass *= 2;
    expectNear({{wallImpact(heavier, {4, 0, 0}), 2 * headOn, 1e-5}},
               "A heavier sphere transfers proportionally more momentum");
}

void steadyContactChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    auto landing = rolling({0, -3, ballRadius + .001f}, {0, 0, -2});
    const auto rebound = advanceBall(plane, level.physics.ball, landing, {}, dt);
    expect(!rebound.floor && rebound.impactImpulse > 0 && landing.velocity.z > 0,
           "A rebound reports impact even when the final pose is airborne");
    expectEqual(advanceBall(plane, level.physics.ball, landing, {}, dt).impactImpulse, 0,
                "A step after rebound does not replay the collision");
    auto pressed = rolling({level.layout.halfSize.x - ballRadius, 0, ballRadius}, {0, 0, 0});
    float pressingImpulse = 0;
    for (int i = 0; i < 120; ++i)
        pressingImpulse = std::max(
            pressingImpulse, advanceBall(plane, level.physics.ball, pressed, {3, 0, -9}, dt).impactImpulse);
    expectEqual(pressingImpulse, 0, "Sustained pressure against the floor and wall generates no impacts");

    auto alongWall = rolling({level.layout.halfSize.x - ballRadius, -3, ballRadius}, {0, 6, 0});
    float grazingImpulse = 0;
    for (int i = 0; i < 60; ++i)
        grazingImpulse = std::max(
            grazingImpulse, advanceBall(plane, level.physics.ball, alongWall, {3, 0, -9}, dt).impactImpulse);
    expect(alongWall.position.y > -1 && grazingImpulse == 0,
           "Rolling along a wall under steady sideways load does not repeat impact events");
}

void cornerContactChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    auto corner = rolling({11.58f, 5.58f, ballRadius}, {5, 5, 0});
    for (int i = 0; i < 120; ++i)
        advanceBall(plane, level.physics.ball, corner, {3, 3, -9}, dt);
    expect(corner.position.x <= 11.6001f && corner.position.y <= 5.6001f &&
               corner.position.z >= ballRadius - 1e-4f,
           "Multiple floor and wall contacts retain a valid pose");
    // The support point of the rounded corner is a real convex vertex of the sweep.
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1));
    const auto vertex =
        *std::ranges::max_element(plane.vertices(), {}, [&](glm::vec3 p) { return glm::dot(p, diagonal); });
    BallState vertexHit;
    vertexHit.position = vertex + diagonal * (ballRadius + .25f);
    vertexHit.velocity = -100.0f * diagonal;
    advanceBall(plane, level.physics.ball, vertexHit, {}, dt);
    expect(glm::dot(vertexHit.velocity, diagonal) > 35 &&
               glm::length(glm::cross(vertexHit.velocity, diagonal)) < .01f,
           "A swept vertex impact uses the sphere-to-vertex normal");
    BallState overlap;
    overlap.position.z = ballRadius - .003f;
    advanceBall(plane, level.physics.ball, overlap, gravity, dt);
    expect(std::abs(overlap.position.z - ballRadius) < 1e-5f && glm::length(overlap.velocity) < 1e-5f,
           "An initial shallow penetration is recovered without launching the ball");
}

void flightChecks()
{
    const auto level = contactLevel();
    const BoardMesh plane(level);
    auto flight = rolling({0, 0, 2}, {1, -2, 0});
    flight.angularVelocity = {2, 4, -3};
    const auto spin = flight.angularVelocity;
    for (int i = 0; i < 24; ++i)
        expect(!advanceBall(plane, level.physics.ball, flight, gravity, dt).floor,
               "A free-flying ball has no floor support");
    expect(std::abs(flight.velocity.z + 9.81f * .2f) < 1e-4f && flight.angularVelocity == spin &&
               std::abs(glm::dot(flight.orientation,
                                 glm::angleAxis(glm::length(spin) * .2f, glm::normalize(spin)))) > .99999f,
           "Flight integrates gravity and independent spin");
}

void openingChecks()
{
    for (float radius : {.56f, 1.65f})
    {
        auto level = contactLevel();
        level.layout.areas.push_back(circularPit({0, 0}, radius));
        const BoardMesh mesh(level);
        auto crossing = rolling({-radius - .1f, 0, ballRadius}, {6, 0, 0});
        bool airborne = false, recovered = false, touchedThroat = false;
        for (int i = 0; i < 230; ++i)
        {
            const float vx = crossing.velocity.x;
            bool supported = advanceBall(mesh, level.physics.ball, crossing, gravity, dt).floor.has_value();
            airborne |= !supported;
            recovered |= airborne && supported && crossing.position.x > radius;
            touchedThroat |= crossing.position.z < 0 && vx > 0 && crossing.velocity.x < 0;
            if (crossing.position.z < -3)
                break;
        }
        expect(airborne && (radius < 1 ? recovered : crossing.position.z < -2),
               "At identical entry speed the far lip recovers a narrow crossing and the wider opening loses "
               "the ball");
        if (radius > 1)
            expect(touchedThroat, "The far shaft wall changes horizontal velocity during a deep fall");
    }
}

void airborneCheckpointChecks()
{
    // Hop over a checkpoint. The ball stays above its capture zone for longer than a capture takes.
    LevelDefinition route;
    route.layout.halfSize = {12, 6};
    route.layout.spawn = {-3.4f, 0};
    route.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(0, 0), .9f)};
    const auto zone = route.layout.objects[0]->holdRule()->zone;
    const float takeoff = -1.55f * route.layout.objects[0]->seat().radius;
    BoardSimulation run(route);
    for (int i = 0; i < 600 && run.frame().ball.position.x < takeoff; ++i)
        run.step({{1, 0}, 25});
    run.step({{}, 0, {}, run.hopSpeed()});
    unsigned airborneCheckpointTicks = 0;
    for (int i = 0; i < 600 && run.frame().ball.position.x < 2.5f; ++i)
    {
        run.step({});
        const auto& frame = run.frame();
        if (zone.contains(glm::vec2(frame.ball.position)) && !frame.floorContact)
            ++airborneCheckpointTicks;
        expect(!heldObject(frame) && !frame.respawnObject,
               "Crossing a checkpoint in the air never charges it");
    }
    expect(airborneCheckpointTicks >= captureDurationTicks && run.frame().ball.position.x >= 2.5f &&
               !run.frame().fall && !run.frame().respawns,
           "A hop over a checkpoint rejoins the floor with no loss or capture");
}

void floorSeamChecks()
{
    const auto level = contactLevel();
    // Roll across many triangle seams and compare with the same pass on a simple flat board.
    const BoardMesh withSeams(makePrototypeLevel());
    auto smoothLevel = makePrototypeLevel();
    smoothLevel.layout.areas.clear();
    const BoardMesh smoothMesh(smoothLevel);
    auto smooth = rolling({-6, -6, ballRadius}, {0, 5, 0});
    auto tessellated = smooth;
    for (int i = 0; i < 240; ++i)
    {
        advanceBall(smoothMesh, smoothLevel.physics.ball, smooth, gravity, dt);
        advanceBall(withSeams, level.physics.ball, tessellated, gravity, dt);
        expectNear({{tessellated.velocity.z, 0, 1e-5}, {tessellated.position.z, ballRadius, 1e-5}},
                   "Crossing a coplanar seam never creates a vertical kick");
    }
    expect(glm::distance(tessellated.position, smooth.position) < 1e-4f,
           "Flat motion is independent of the triangles used to tile the floor");
}
} // namespace vt::checks

#include "ball_contacts.h"
#include "board_simulation.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <set>
#include <stdexcept>

namespace
{
int failures = 0;

void expect(bool condition, const char* message)
{
    if (!condition)
    {
        std::fprintf(stderr, "%s\n", message);
        ++failures;
    }
}

void steps(vt::BoardSimulation& simulation, int count, glm::vec2 tilt = {}, float degrees = 25)
{
    for (int i = 0; i < count; ++i)
        simulation.step(tilt, degrees);
}
struct RollMeasurement
{
    int travelTicks;
    float coastDistance;
};

RollMeasurement measureRolling(vt::BoardSimulation& board)
{
    const float start = board.frame().ball.position.x;
    int travelTicks = 0;
    while (board.frame().ball.position.x - start < .75f && travelTicks < 600)
    {
        board.step({1, 0}, 10);
        ++travelTicks;
    }
    expect(travelTicks < 600, "The ball must reach the measuring line at a 10 degree tilt");
    const float coastStart = board.frame().ball.position.x;
    steps(board, 1200);
    expect(glm::length(board.frame().ball.velocity) == 0, "The ball must come to rest on the measuring lane");
    return {travelTicks, board.frame().ball.position.x - coastStart};
}

void floorPatternChecks()
{
    using namespace vt;
    auto prototype = makePrototypeLevel();
    BoardSimulation board(prototype);
    const auto& patch = prototype.materialRegions.front();
    expect(board.mesh()->materialAt(BoardSurface::Floor, {patch.center, 0}) == BoardMaterial::Grip &&
               board.mesh()->materialAt(BoardSurface::Floor, {prototype.start, 0}) ==
                   BoardMaterial::Checkerboard,
           "The starting layout has a repeatable comparison patch");

    float lowest = 1, highest = 0;
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        auto layout = makeRandomLevel(seed);
        board.reset(layout);
        const auto mesh = board.mesh();
        int playable = 0, rough = 0;
        for (int y = 0; y < 90; ++y)
            for (int x = 0; x < 80; ++x)
            {
                const auto p =
                    ((glm::vec2(x + .37f, y + .63f) / glm::vec2(80, 90)) * 2.f - 1.f) * layout.halfSize;
                if (std::any_of(layout.holes.begin(), layout.holes.end(), [&](BoardHole h)
                                { return h.radius > 0 && glm::distance(p, h.center) < h.radius; }))
                    continue;
                ++playable;
                if (mesh->materialAt(BoardSurface::Floor, {p, 0}) == BoardMaterial::Grip)
                    ++rough;
            }
        const float fraction = float(rough) / playable;
        lowest = std::min(lowest, fraction);
        highest = std::max(highest, fraction);
        expect(fraction >= .15f && fraction <= .20f &&
                   mesh->materialAt(BoardSurface::West, {}) == BoardMaterial::Border,
               "Generated roughness occupies the target fraction of playable floor only");
        auto tuned = layout.physicsSettings();
        tuned.surfaces[static_cast<std::size_t>(BoardMaterial::Grip)].rollingResistance = .14f;
        tuned.ball.material.rollingResistance = .09f;
        board.restartWithPhysics(tuned);
        expect(mesh == board.mesh(), "Changing a finish or ball preserves the layout");
    }
    const auto layout = makeRandomLevel(0);
    const BoardMesh original(layout), replay(makeRandomLevel(0)), another(makeRandomLevel(1));
    expect(original.floorPattern().samples() == replay.floorPattern().samples() &&
               original.floorPattern().samples() != another.floorPattern().samples(),
           "Equal seeds reconstruct the field and different seeds change the surface pattern");
    auto overridden = layout;
    overridden.materialRegions[0] = {BoardSurface::Floor, {0, 0}, 40, BoardMaterial::Checkerboard};
    const BoardMesh overrideMesh(overridden);
    bool found = false;
    for (auto vertex : original.vertices())
        if (original.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Grip)
        {
            found = true;
            expect(overrideMesh.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Checkerboard,
                   "Authored regions override generated patches");
            break;
        }
    expect(found, "The override test must actually find generated rough floor");
    std::printf("Generated rough floor over 16 layouts: %.1f to %.1f percent\n", 100 * lowest, 100 * highest);
}

void meshChecks()
{
    auto level = vt::makePrototypeLevel();
    const vt::BoardMesh mesh(level);
    const auto vertices = mesh.vertices();
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::set<Edge> floorEdges;
    std::set<Edge> lipEdges;
    float floorArea = 0;
    for (const auto& triangle : mesh.triangles())
    {
        const auto& v = triangle.vertices;
        const auto a = vertices[v[0]], b = vertices[v[1]], c = vertices[v[2]];
        if (triangle.surface == vt::BoardSurface::Floor)
        {
            expect(triangle.normal.z > .99f, "The floor triangles face up");
            floorArea += glm::cross(b - a, c - a).z * .5f;
        }
        for (std::size_t i = 0; i < v.size(); ++i)
        {
            const auto next = v[(i + 1) % v.size()];
            const Edge edge = std::minmax(v[i], next);
            if (triangle.surface == vt::BoardSurface::Floor)
                floorEdges.insert(edge);
            if (triangle.surface == vt::BoardSurface::Hole && vertices[edge.first].z == 0 &&
                vertices[edge.second].z == 0)
                lipEdges.insert(edge);
        }
    }
    constexpr float sides = 64;
    float expectedArea = 4 * level.halfSize.x * level.halfSize.y;
    for (const auto& hole : level.holes)
    {
        expectedArea -= sides * .5f * std::sin(glm::two_pi<float>() / sides) * hole.radius * hole.radius;
        expect(mesh.candidates({hole.center, 0}, {hole.center, 0}, .03f).empty(),
               "The center of an opening has no floor triangles");
    }
    expect(std::abs(expectedArea - floorArea) < .002f,
           "The floor area excludes exactly the four polygonal openings");
    expect(!lipEdges.empty() &&
               std::includes(floorEdges.begin(), floorEdges.end(), lipEdges.begin(), lipEdges.end()),
           "The floor and bevel share indexed edges around each hole");

    const float radius = level.ball.radius;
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
    for (const auto& hole : level.holes)
    {
        compareWithBruteForce({hole.center, .5f}, {hole.center, -3.2f});
        const auto shaft = mesh.candidates({hole.center - glm::vec2(hole.radius, 0), -1.5f},
                                           {hole.center + glm::vec2(hole.radius, 0), -1.5f}, radius);
        expect(!shaft.empty() &&
                   std::all_of(shaft.begin(), shaft.end(),
                               [&](auto i) { return mesh.triangles()[i].surface == vt::BoardSurface::Hole; }),
               "A query under the board can reach the open throat walls without hitting the floor");
    }

    level.materialRegions[0] = {vt::BoardSurface::Floor, {0, 0}, .9f, vt::BoardMaterial::Grip};
    level.materialRegions[1] = {vt::BoardSurface::West, {2, .25f}, .18f, vt::BoardMaterial::Grip};
    level.materialRegions[2] = {vt::BoardSurface::Floor, {.6f, 0}, .10f, vt::BoardMaterial::Border};
    vt::BoardSimulation board(level);
    const auto surface = board.mesh();
    expect(surface->materialAt(vt::BoardSurface::Floor, {0, -.25f, 0}) == vt::BoardMaterial::Grip &&
               surface->materialAt(vt::BoardSurface::Floor, {0, .25f, 0}) == vt::BoardMaterial::Grip &&
               surface->materialAt(vt::BoardSurface::Floor, {0, 1, 0}) == vt::BoardMaterial::Checkerboard &&
               surface->materialAt(vt::BoardSurface::Floor, {.6f, 0, 0}) == vt::BoardMaterial::Border,
           "Circle coverage crosses floor triangle edges and later regions override earlier ones");
    expect(surface->materialAt(vt::BoardSurface::West, {-8, 2, .25f}) == vt::BoardMaterial::Grip &&
               surface->materialAt(vt::BoardSurface::West, {-8, 2, .6f}) == vt::BoardMaterial::Border &&
               surface->materialAt(vt::BoardSurface::East, {8, 2, .25f}) == vt::BoardMaterial::Border,
           "A wall region uses its own tangential and vertical coordinates");
    board.restartWithPhysics(level.physicsSettings());
    expect(board.mesh() == surface, "Replay retains the same CPU and renderer geometry");
    level.holes[0].radius += .1f;
    board.reset(level);
    expect(board.mesh() != surface && board.mesh()->matches(level),
           "An altered hole replaces the shared mesh");
}

void contactChecks()
{
    using namespace vt;
    constexpr float dt = BoardSimulation::stepSeconds;
    const glm::vec3 gravity{0, 0, -9.81f};
    LevelDefinition level;
    level.halfSize = {12, 6};
    level.materialRegions[0] = {BoardSurface::Floor, {0, 2}, 3, BoardMaterial::Grip};
    const BoardMesh plane(level);
    const auto rolling = [&](glm::vec3 position, glm::vec3 velocity)
    {
        BallState ball;
        ball.position = position;
        ball.velocity = velocity;
        ball.angularVelocity = glm::cross(glm::vec3(0, 0, 1), velocity) / level.ball.radius;
        return ball;
    };

    // Start on the floor without spin, so slip and translation are initially independent.
    BallState sliding;
    sliding.position = {-4, -2, level.ball.radius};
    sliding.velocity = {2, 0, 0};
    advanceBall(plane, level, sliding, gravity, dt);
    expect(sliding.velocity.x > 1.8f && sliding.angularVelocity.y > 0 &&
               sliding.angularVelocity.y * level.ball.radius < .1f,
           "Kinetic friction spins the sphere up gradually");
    for (int i = 0; i < 100; ++i)
        advanceBall(plane, level, sliding, gravity, dt);
    expect(sliding.velocity.x > .5f &&
               std::abs(sliding.velocity.x - sliding.angularVelocity.y * level.ball.radius) < 1e-4f,
           "Sliding converges to rolling at the contact point");

    auto floorBall = rolling({-1, -3, level.ball.radius}, {1, 0, 0});
    auto gripBall = rolling({-1, 2, level.ball.radius}, {1, 0, 0});
    std::optional<FloorContact> floor, grip;
    for (int i = 0; i < 120; ++i)
    {
        floor = advanceBall(plane, level, floorBall, gravity, dt).floor;
        grip = advanceBall(plane, level, gripBall, gravity, dt).floor;
    }
    expect(floor && grip && floor->material == BoardMaterial::Checkerboard &&
               grip->material == BoardMaterial::Grip &&
               std::abs(floor->tangentialSpeed - floorBall.velocity.x) < 1e-5f &&
               std::abs(grip->tangentialSpeed - gripBall.velocity.x) < 1e-5f,
           "Floor contact reports the actual finish and speed along its surface");
    expect(gripBall.velocity.x + .2f < floorBall.velocity.x, "The same ball slows more on the Grip region");
    const auto pair = combineMaterials(level.ball.material, level.surfaces[1]);
    const auto reverse = combineMaterials(level.surfaces[1], level.ball.material);
    expect(std::abs(pair.restitution - .38f) < 1e-6f && pair.staticFriction == reverse.staticFriction &&
               pair.slidingFriction == reverse.slidingFriction && pair.restitution == reverse.restitution &&
               pair.rollingResistance == reverse.rollingResistance,
           "Contact material mixing is symmetric and preserves the baseline wall restitution");

    // Hit the wall obliquely in one step, then integrate the remaining fraction on the rebound.
    auto impact = rolling({10, 0, .42f}, {430, 7, 0});
    impact.angularVelocity = {0, 0, 2};
    advanceBall(plane, level, impact, {}, dt);
    expect(impact.velocity.x < -100 && impact.velocity.y > 0 && impact.position.x < 11.2f,
           "A fast oblique hit resolves before the wall and advances the residual time");
    const auto wallImpact = [&](const LevelDefinition& settings, glm::vec3 velocity)
    {
        auto ball = rolling({level.halfSize.x - level.ball.radius - .001f, 0, .42f}, velocity);
        return advanceBall(plane, settings, ball, {}, dt).impactImpulse;
    };
    const float headOn = wallImpact(level, {4, 0, 0});
    const float glancing = wallImpact(level, {1, std::sqrt(15.f), 0});
    expect(std::abs(headOn - level.ball.mass * 4 * (1 + pair.restitution)) < 1e-5f &&
               std::abs(4 * glancing - headOn) < 1e-5f,
           "At equal speed, wall impact impulse follows the normal velocity");
    auto heavier = level;
    heavier.ball.mass *= 2;
    expect(std::abs(wallImpact(heavier, {4, 0, 0}) - 2 * headOn) < 1e-5f,
           "A heavier sphere transfers proportionally more momentum");
    auto landing = rolling({0, -3, level.ball.radius + .001f}, {0, 0, -2});
    const auto rebound = advanceBall(plane, level, landing, {}, dt);
    expect(!rebound.floor && rebound.impactImpulse > 0 && landing.velocity.z > 0,
           "A rebound reports impact even when the final pose is airborne");
    expect(advanceBall(plane, level, landing, {}, dt).impactImpulse == 0,
           "A step after rebound does not replay the collision");
    auto pressed = rolling({level.halfSize.x - level.ball.radius, 0, level.ball.radius}, {0, 0, 0});
    float pressingImpulse = 0;
    for (int i = 0; i < 120; ++i)
        pressingImpulse =
            std::max(pressingImpulse, advanceBall(plane, level, pressed, {3, 0, -9}, dt).impactImpulse);
    expect(pressingImpulse == 0, "Sustained pressure against the floor and wall generates no impacts");

    auto alongWall = rolling({level.halfSize.x - level.ball.radius, -3, level.ball.radius}, {0, 6, 0});
    float grazingImpulse = 0;
    for (int i = 0; i < 60; ++i)
        grazingImpulse =
            std::max(grazingImpulse, advanceBall(plane, level, alongWall, {3, 0, -9}, dt).impactImpulse);
    expect(alongWall.position.y > -1 && grazingImpulse == 0,
           "Rolling along a wall under steady sideways load does not repeat impact events");

    auto corner = rolling({11.58f, 5.58f, level.ball.radius}, {5, 5, 0});
    for (int i = 0; i < 120; ++i)
        advanceBall(plane, level, corner, {3, 3, -9}, dt);
    expect(corner.position.x <= 11.6001f && corner.position.y <= 5.6001f &&
               corner.position.z >= level.ball.radius - 1e-4f,
           "Multiple floor and wall contacts retain a valid pose");
    // Aim directly at a convex corner from outside all three face projections.
    const glm::vec3 vertex{level.halfSize + boardWallThickness, level.wallHeight};
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1));
    BallState vertexHit;
    vertexHit.position = vertex + diagonal * (level.ball.radius + .25f);
    vertexHit.velocity = -100.0f * diagonal;
    advanceBall(plane, level, vertexHit, {}, dt);
    expect(glm::dot(vertexHit.velocity, diagonal) > 35 &&
               glm::length(glm::cross(vertexHit.velocity, diagonal)) < .01f,
           "A swept vertex impact uses the sphere-to-vertex normal");
    BallState overlap;
    overlap.position.z = level.ball.radius - .003f;
    advanceBall(plane, level, overlap, gravity, dt);
    expect(std::abs(overlap.position.z - level.ball.radius) < 1e-5f && glm::length(overlap.velocity) < 1e-5f,
           "An initial shallow penetration is recovered without launching the ball");

    auto flight = rolling({0, 0, 2}, {1, -2, 0});
    flight.angularVelocity = {2, 4, -3};
    const auto spin = flight.angularVelocity;
    for (int i = 0; i < 24; ++i)
        expect(!advanceBall(plane, level, flight, gravity, dt).floor,
               "A free-flying ball has no floor support");
    expect(std::abs(flight.velocity.z + 9.81f * .2f) < 1e-4f && flight.angularVelocity == spin &&
               std::abs(glm::dot(flight.orientation,
                                 glm::angleAxis(glm::length(spin) * .2f, glm::normalize(spin)))) > .99999f,
           "Flight integrates gravity and independent spin");

    for (float radius : {.56f, 1.65f})
    {
        level.holes[0] = {{0, 0}, radius};
        const BoardMesh mesh(level);
        auto crossing = rolling({-radius - .1f, 0, level.ball.radius}, {6, 0, 0});
        bool airborne = false, recovered = false, touchedThroat = false;
        for (int i = 0; i < 230; ++i)
        {
            const float vx = crossing.velocity.x;
            bool supported = advanceBall(mesh, level, crossing, gravity, dt).floor.has_value();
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

    // Approach a small opening under ordinary player input, level the board at the rim,
    // then fly through a checkpoint for longer than the capture time.
    LevelDefinition route;
    route.halfSize = {12, 6};
    route.start = {-8, 0};
    route.goal = {7, 3};
    route.holes[0] = {{0, 0}, .56f};
    route.checkpoints[0] = {{1.65f, 0}, .78f};
    BoardSimulation run(route);
    int airborneCheckpointTicks = 0;
    bool crossed = false;
    for (int i = 0; i < 600 && !crossed; ++i)
    {
        const auto x = run.frame().ball.position.x;
        run.step(x < -.65f ? glm::vec2(1, 0) : glm::vec2(0), 25);
        const auto& frame = run.frame();
        if (glm::distance(glm::vec2(frame.ball.position), route.checkpoints[0].center) <
                route.checkpoints[0].radius &&
            frame.ball.position.z > route.ball.radius + .01f)
        {
            ++airborneCheckpointTicks;
            expect(frame.checkpointHold == 0 && !frame.chargingCheckpoint && !frame.activeCheckpoint,
                   "Crossing a checkpoint in the air never charges it");
        }
        crossed = frame.ball.position.x > 2.5f && frame.ball.position.z <= route.ball.radius + .001f;
    }
    expect(airborneCheckpointTicks >= 24 && crossed && !run.frame().falling && !run.frame().respawns,
           "A playable flight over a checkpoint rejoins the floor with no loss or capture");

    // Roll across many triangle seams and compare with the same pass on a simple flat board.
    const BoardMesh withSeams(makePrototypeLevel());
    auto smoothLevel = makePrototypeLevel();
    smoothLevel.holes = {};
    const BoardMesh smoothMesh(smoothLevel);
    auto smooth = rolling({-6, -6, level.ball.radius}, {0, 5, 0});
    auto tessellated = smooth;
    for (int i = 0; i < 240; ++i)
    {
        advanceBall(smoothMesh, smoothLevel, smooth, gravity, dt);
        advanceBall(withSeams, level, tessellated, gravity, dt);
        expect(std::abs(tessellated.velocity.z) < 1e-5f &&
                   std::abs(tessellated.position.z - level.ball.radius) < 1e-5f,
               "Crossing a coplanar seam never creates a vertical kick");
    }
    expect(glm::distance(tessellated.position, smooth.position) < 1e-4f,
           "Flat motion is independent of the triangles used to tile the floor");
}

void physicsSettingsChecks()
{
    vt::LevelDefinition lane;
    lane.halfSize = {8, 5};
    lane.start = {-5, 0};
    lane.goal = {6, 3};
    lane.startRadius = .001f;
    const auto defaults = lane.physicsSettings();
    vt::BoardSimulation board(lane);
    board.step({1, 0}, 1.9f);
    expect(board.frame().ball.velocity.x == 0, "The default ball must stay put at 1.9 degrees");
    board.step({1, 0}, 2.1f);
    expect(board.frame().ball.velocity.x > 0, "The default ball must roll at 2.1 degrees");

    board.reset(lane);
    const auto reference = measureRolling(board);
    expect(std::abs(reference.travelTicks * vt::BoardSimulation::stepSeconds - 1.35f) < .015f &&
               std::abs(reference.coastDistance - 2.964f) < .03f,
           "The default material pair reproduces the measured 2A travel and coast");
    board.restartWithPhysics(defaults);
    const auto replay = measureRolling(board);
    expect(reference.travelTicks == replay.travelTicks && reference.coastDistance == replay.coastDistance,
           "Reapplying level defaults reproduces the same run");

    auto settings = defaults;
    settings.ball.mass *= 2;
    board.restartWithPhysics(settings);
    const auto heavier = measureRolling(board);
    expect(reference.travelTicks == heavier.travelTicks &&
               std::abs(reference.coastDistance - heavier.coastDistance) < 1e-4f,
           "Changing mass alone must not change the rolling baseline");

    settings = defaults;
    settings.ball.inertiaRatio = .4f;
    board.restartWithPhysics(settings);
    expect(measureRolling(board).travelTicks < reference.travelTicks,
           "Lower rotational inertia reduces the time to the measuring line");

    settings = defaults;
    settings.ball.material.rollingResistance = .08f;
    board.restartWithPhysics(settings);
    const auto rougher = measureRolling(board);
    expect(rougher.travelTicks > reference.travelTicks && rougher.coastDistance < reference.coastDistance,
           "More rolling resistance slows acceleration and shortens the coast");
    std::printf("Physics baseline (10 deg, 0.75 u): %.3f s, coast %.3f u\n",
                reference.travelTicks * vt::BoardSimulation::stepSeconds, reference.coastDistance);

    vt::LevelDefinition nearHole;
    nearHole.start = {-1.38f, 0};
    nearHole.holes[0] = {{0, 0}, .9f};
    board.reset(nearHole);
    steps(board, 12, {-1, 0});
    const auto before = board.frame();
    settings = nearHole.physicsSettings();
    settings.ball.radius = .6f;
    try
    {
        board.restartWithPhysics(settings);
        expect(false, "A radius overlapping the hole at spawn must be rejected");
    }
    catch (const std::invalid_argument&)
    {
        expect(board.level().ball.radius == nearHole.ball.radius &&
                   board.frame().ball.position == before.ball.position && board.frame().tick == before.tick,
               "A rejected edit must retain the active level and run");
    }
    settings.ball.radius = .2f;
    board.restartWithPhysics(settings);
    expect(board.level().start == nearHole.start && board.level().goal == nearHole.goal &&
               board.frame().tick == 0 && board.frame().ball.position.z == settings.ball.radius,
           "Applying a valid edit restarts the same layout with the edited radius");
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        board.reset(vt::makeRandomLevel(seed, settings));
        expect(board.level().ball.radius == settings.ball.radius, "New layouts retain the settings");
        const auto randomizedStart = board.level().start;
        board.restartWithPhysics(defaults);
        expect(board.level().start == randomizedStart && board.level().ball.radius == defaults.ball.radius,
               "Level defaults still fit at a random spawn generated with a smaller ball");
    }
}
} // namespace

int main()
{
    meshChecks();
    floorPatternChecks();
    contactChecks();
    physicsSettingsChecks();
    vt::LevelDefinition level;
    vt::BoardSimulation board(level);
    steps(board, 120);
    expect(glm::vec2(board.frame().ball.position) == level.start &&
               glm::length(board.frame().ball.velocity) == 0,
           "A level board must keep a resting ball at its spawn");

    steps(board, 84, {1, 0});
    const auto moving = board.frame().ball;
    expect(moving.position.x > level.start.x && moving.velocity.x > 0,
           "Tilt must accelerate the ball downhill");
    expect(std::abs(moving.angularVelocity.y - moving.velocity.x / level.ball.radius) < 1e-4f,
           "Contact must couple linear and angular velocity");
    const glm::quat rotation =
        glm::angleAxis((moving.position.x - level.start.x) / level.ball.radius, glm::vec3(0, 1, 0));
    expect(std::abs(glm::dot(rotation, moving.orientation)) > .9999f,
           "Physical orientation must accumulate the angle of no-slip rolling");
    steps(board, 1);
    expect(board.frame().ball.velocity.x > 0 && board.frame().ball.velocity.x < moving.velocity.x,
           "After leveling, inertia still moves the ball while resistance slows it");
    board.reset(level);
    steps(board, 36, {1, 0});
    const auto onStart = board.frame().ball;
    steps(board, 1);
    expect(onStart.position.x < level.start.x + level.startRadius &&
               board.frame().ball.velocity.x > onStart.velocity.x,
           "A displaced ball accelerates away from the start even after the board is leveled");
    const float coastStart = board.frame().ball.position.x;
    steps(board, 1200);
    expect(board.frame().ball.position.x > coastStart &&
               board.frame().ball.position.x < level.halfSize.x - level.ball.radius,
           "Rolling resistance must stop the ball before any wall contact");
    expect(glm::length(board.frame().ball.velocity) == 0 &&
               glm::length(board.frame().ball.angularVelocity) == 0,
           "Resistance must stop translation and rotation");

    board.reset(level);
    bool bounced = false;
    for (int i = 0; i < 400; ++i)
    {
        board.step({1, 0}, 50);
        const auto& ball = board.frame().ball;
        const auto limits = level.halfSize - level.ball.radius;
        expect(std::abs(ball.position.x) <= limits.x && std::abs(ball.position.y) <= limits.y,
               "Swept wall collision must contain the whole ball");
        bounced |= ball.velocity.x < 0;
    }
    expect(bounced, "A direct hit must rebound from the wall");
    expect(level.wallHeight > level.ball.radius, "The visible wall must extend above the center of the ball");

    level.start = level.goal + glm::vec2(-.58f, 0);
    board.reset(level);
    steps(board, 1);
    expect(board.frame().goal == vt::GoalState::Attracting && board.frame().ball.velocity.x > 0,
           "A slow ball inside the goal must be pulled toward its center");
    steps(board, 900);
    expect(board.frame().goal == vt::GoalState::Complete && board.frame().goalHold == 1,
           "The goal must catch and settle a slow ball");
    const auto completeTick = board.frame().tick;
    steps(board, 100, {-1, 0});
    expect(board.frame().tick == completeTick, "A completed board must stay settled");
    expect(board.frame().tiltRadians.x < 0, "A completed board must keep following the tilt command");

    level.start = {-3.5f, 0};
    level.goal = {1, 0};
    board.reset(level);
    bool entered = false;
    bool passedThrough = false;
    for (int i = 0; i < 330; ++i)
    {
        board.step({1, 0}, 55);
        entered |= board.frame().goal == vt::GoalState::Attracting;
        passedThrough |= entered && board.frame().goal == vt::GoalState::Outside &&
                         board.frame().ball.position.x > level.goal.x;
    }
    expect(passedThrough, "A fast ball must be able to cross the goal without being awarded a win");

    level = {};
    board.reset(level);
    for (int i = 0; i < 1500 && board.frame().goal != vt::GoalState::Complete; ++i)
    {
        const auto& ball = board.frame().ball;
        const glm::vec2 offset = level.goal - glm::vec2(ball.position);
        const glm::vec2 steer = glm::clamp(0.40f * offset - 0.72f * glm::vec2(ball.velocity), -1.0f, 1.0f);
        board.step(steer, 25);
    }
    expect(board.frame().goal == vt::GoalState::Complete,
           "The authored board must be completable from spawn using ordinary tilt input");

    auto largeLevel = vt::makePrototypeLevel();
    largeLevel.start.y += .25f; // Approach the rim on a line that misses the center of the hole.
    vt::BoardSimulation prototype(largeLevel);
    expect(largeLevel.halfSize == glm::vec2(8, 10), "The playable prototype uses the expanded board");
    const auto firstHole = largeLevel.holes.front();
    bool rolledOverLip = false;
    for (int i = 0; i < 220 && !prototype.frame().falling; ++i)
    {
        prototype.step({1, 0}, 25);
        const auto& frame = prototype.frame();
        const float inset =
            firstHole.radius - glm::distance(glm::vec2(frame.ball.position), firstHole.center);
        rolledOverLip |= inset > .06f && !frame.falling && frame.ball.position.z < largeLevel.ball.radius;
    }
    const auto entry = prototype.frame().ball;
    expect(rolledOverLip && prototype.frame().falling && entry.position.z < -largeLevel.ball.radius &&
               entry.velocity.z < 0,
           "Loss is confirmed only below the mouth after a continuous descent over the rim");
    steps(prototype, 8);
    expect(prototype.frame().falling && prototype.frame().ball.position.z < entry.position.z,
           "A confirmed loss continues along the simulated trajectory");
    int waiting = 8;
    while (!prototype.frame().respawns && waiting < 145)
    {
        prototype.step({}, 25);
        ++waiting;
    }
    expect(waiting >= 36 && waiting < 144, "Fall presentation includes time already spent below the rim");
    expect(!prototype.frame().falling && prototype.frame().respawns == 1 &&
               prototype.frame().ball.position == glm::vec3(largeLevel.start, largeLevel.ball.radius) &&
               glm::length(prototype.frame().ball.velocity) == 0 &&
               glm::length(prototype.frame().ball.angularVelocity) == 0,
           "The same layout respawns a stationary ball at its start");

    vt::LevelDefinition checkpointLevel;
    checkpointLevel.start = {-2.3f, 0};
    checkpointLevel.checkpoints[0] = {{0, 0}, .16f};
    board.reset(checkpointLevel);
    bool chargedOnPass = false;
    for (int i = 0; i < 170; ++i)
    {
        board.step({1, 0}, 25);
        chargedOnPass |= board.frame().checkpointHold > 0;
    }
    expect(chargedOnPass && !board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0,
           "Leaving a checkpoint before the hold completes clears its progress");

    checkpointLevel.checkpoints[0] = {{-1.25f, 0}, .45f};
    checkpointLevel.checkpoints[1] = {{-.05f, 0}, .60f};
    checkpointLevel.holes[0] = {{1.65f, 0}, .85f};
    board.reset(checkpointLevel);
    bool showedProgress = false;
    bool firstActive = false;
    for (int i = 0; i < 300 && !board.frame().falling; ++i)
    {
        board.step({1, 0}, 25);
        const auto& frame = board.frame();
        showedProgress |= frame.chargingCheckpoint == 0 && frame.checkpointHold > 0 &&
                          frame.checkpointHold < 1 && !frame.activeCheckpoint;
        firstActive |= frame.activeCheckpoint == 0;
    }
    expect(showedProgress && firstActive && board.frame().activeCheckpoint == 1 && board.frame().falling,
           "Checkpoint progress leads to activation and a later checkpoint replaces the first one");
    for (int i = 0; i < 145 && !board.frame().respawns; ++i)
        board.step({}, 25);
    expect(board.frame().respawns == 1 && board.frame().activeCheckpoint == 1 &&
               board.frame().ball.position ==
                   glm::vec3(checkpointLevel.checkpoints[1].center, checkpointLevel.ball.radius),
           "After the fall, the ball respawns at the most recently activated checkpoint");
    board.reset(checkpointLevel);
    expect(!board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0,
           "A new run clears checkpoint selection and progress");

    // A ball that reaches the hole bevel before the board levels must roll into the hole, not hover.
    vt::LevelDefinition lipLevel;
    lipLevel.start = {-1.0f, 0};
    lipLevel.holes[0] = {{1.5f, 0}, 0.90f};
    board.reset(lipLevel);
    for (int i = 0; i < 300 && !board.frame().falling &&
                    lipLevel.holes[0].radius -
                            glm::distance(glm::vec2(board.frame().ball.position), lipLevel.holes[0].center) <=
                        .12f;
         ++i)
        board.step({1, 0}, 20);
    expect(!board.frame().falling, "The ball should still be on the bevel when the board levels");
    steps(board, 120);
    expect(board.frame().falling, "A ball on the hole bevel must roll into the hole even on a level board");

    for (std::uint32_t seed = 0; seed < 64; ++seed)
    {
        const auto layout = vt::makeRandomLevel(seed);
        const auto edge = layout.halfSize - layout.goalRadius;
        expect(glm::distance(layout.start, layout.goal) >= 3.5f && glm::abs(layout.start.x) < edge.x &&
                   glm::abs(layout.goal.x) < edge.x && glm::abs(layout.start.y) < edge.y &&
                   glm::abs(layout.goal.y) < edge.y,
               "Generated markers must be separated and fit inside the board");
        for (const auto& hole : layout.holes)
        {
            expect(glm::distance(layout.start, hole.center) >= hole.radius + layout.ball.radius &&
                       glm::distance(layout.goal, hole.center) >= hole.radius + layout.goalRadius,
                   "Generated markers must stay clear of holes");
        }
        for (const auto& checkpoint : layout.checkpoints)
        {
            expect(glm::distance(layout.start, checkpoint.center) >= checkpoint.radius + layout.ball.radius &&
                       glm::distance(layout.goal, checkpoint.center) >= checkpoint.radius + layout.goalRadius,
                   "Generated markers must stay clear of checkpoints");
        }
    }

    const auto rejects = [&](auto change)
    {
        vt::LevelDefinition invalid;
        change(invalid);
        try
        {
            board.reset(invalid);
        }
        catch (const std::invalid_argument&)
        {
            return true;
        }
        return false;
    };
    expect(rejects([](auto& l) { l.ball.radius = 0; }), "A ball without radius must be rejected");
    expect(rejects([](auto& l) { l.ball.mass = -1; }), "A ball without mass must be rejected");
    expect(rejects([](auto& l) { l.ball.inertiaRatio = 0; }), "Zero inertia must be rejected");
    expect(rejects([](auto& l) { l.surfaces[0].restitution = 1.1f; }),
           "Unbounded restitution must be rejected");
    expect(rejects([](auto& l) { l.ball.material.slidingFriction = 1.0f; }),
           "Sliding friction above static friction must be rejected");
    expect(rejects([](auto& l) { l.ball.inertiaRatio = -1; }), "A negative inertia must be rejected");
    expect(rejects([](auto& l) { l.halfSize.x = l.ball.radius; }),
           "A board narrower than the ball must be rejected");
    expect(rejects([](auto& l) { l.startRadius = 0; }), "A start radius must be positive");
    expect(rejects([](auto& l) { l.goalRadius = std::nanf(""); }), "A non-finite goal must be rejected");
    expect(rejects([](auto& l) { l.ball.material.rollingResistance = -.1f; }),
           "Negative resistance must be rejected");
    expect(rejects([](auto& l) { l.holes[0] = {{0, 0}, -1}; }), "Negative hole radius must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.holes[0] = {{0, 0}, .6f};
                   l.holes[1] = {{.5f, 0}, .6f};
               }),
           "Overlapping openings must be rejected");
    expect(rejects([](auto& l) { l.holes[0] = {l.start, .5f}; }), "A hole cannot contain the spawn");
    expect(rejects([](auto& l) { l.goal = {l.halfSize.x, 0}; }),
           "A goal outside the board bounds must be rejected");
    expect(rejects([](auto& l) { l.checkpoints[0] = {l.goal, 0.5f}; }),
           "A checkpoint overlapping the goal must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.checkpoints[0] = {{-1.0f, 0}, 0.6f};
                   l.checkpoints[1] = {{-0.5f, 0}, 0.6f};
               }),
           "Overlapping checkpoints must be rejected");
    level = {};
    level.start = {100, -100};
    board.reset(level);
    const auto limits = level.halfSize - level.ball.radius;
    expect(board.frame().ball.position.x == limits.x && board.frame().ball.position.y == -limits.y,
           "A start outside the board must be clamped to the playable area");
    expect(board.level().start == glm::vec2(limits.x, -limits.y),
           "The stored level must match the clamped start");

    std::printf("Board checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

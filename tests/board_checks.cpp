#include "ball_contacts.h"
#include "board_simulation.h"
#include "board_visual_geometry.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/vector_relational.hpp>
#include <map>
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

constexpr unsigned captureDurationTicks = 3 * vt::BoardSimulation::ticksPerSecond / 10; // 0.3 seconds.

void checkpointTimingChecks()
{
    vt::LevelDefinition level;
    level.start = {0, 2.5f};
    level.checkpoints = {{{{0, 0}, .77f}, {{0, -2.25f}, .77f}}};
    vt::BoardSimulation board(level);
    bool interrupted = false;
    for (std::size_t target : {0u, 1u, 0u})
    {
        const auto& pad = level.checkpoints[target];
        const auto& frame = board.frame();
        const auto previous = frame.activeCheckpoint;
        unsigned held = 0;
        for (int tick = 0; tick < 600 && frame.activeCheckpoint != target; ++tick)
        {
            // Interrupt the first attempt at exactly 75% and land back on the same pad.
            const bool jump = !interrupted && held == 3 * captureDurationTicks / 4;
            const glm::vec2 tilt =
                1.8f * (pad.center - glm::vec2(frame.ball.position)) - .85f * glm::vec2(frame.ball.velocity);
            board.step(tilt, 25.f, {}, jump ? board.hopSpeed() : 0.f);
            const bool inside =
                glm::distance(pad.center, glm::vec2(frame.ball.position)) < pad.captureRadius();
            if (jump)
            {
                interrupted = true;
                expect(inside && !frame.floorContact, "The jump must interrupt a grounded capture");
            }
            held = inside && frame.floorContact ? held + 1 : 0;
            if (held == captureDurationTicks)
            {
                expect(frame.activeCheckpoint == target && !frame.chargingCheckpoint &&
                           frame.checkpointHold == 0,
                       "Only the final consecutive tick activates the checkpoint and clears the timer");
                break;
            }
            expect(frame.activeCheckpoint == previous &&
                       (held ? frame.chargingCheckpoint == target : !frame.chargingCheckpoint) &&
                       std::abs(frame.checkpointHold - float(held) / captureDurationTicks) < 1e-6f,
                   "Every capture starts at one tick, advances linearly and resets on loss of contact");
        }
        expect(held == captureDurationTicks && frame.activeCheckpoint == target,
               "A first capture and a later return both require the full hold");
    }
    expect(interrupted, "The route exercises an interrupted attempt");
}

void grassTrailChecks()
{
    using namespace vt;
    GrassTrail trail;
    const auto touch = [&](unsigned tick, glm::vec2 point)
    { trail.update(tick, standardBallRadius, FloorContact{BoardMaterial::Smooth, 0, point}); };
    for (unsigned i = 0; i <= 240; ++i)
    {
        // A turn followed by a reversal and a change of speed on the same line.
        if (i <= 80)
            touch(i, {.04f * i, 0});
        else if (i <= 160)
            touch(i, {3.2f, .04f * (i - 80)});
        else
            touch(i, {3.2f, 3.2f - .02f * (i - 160)});
    }
    const auto path = trail.samples();
    expect(!path.empty() && path.size() <= GrassTrail::capacity && path.front().tick == 0 &&
               path.back().tick == 240 && std::ranges::count(path, true, &GrassTrail::Sample::start) == 1,
           "A compressed continuous roll retains its endpoints and has no gaps");
    expect(std::ranges::find(path, 80, &GrassTrail::Sample::tick) != path.end() &&
               std::ranges::find(path, 160, &GrassTrail::Sample::tick) != path.end(),
           "Compression preserves a tight turn and a bounce");
    for (unsigned i = 241; i <= 350; ++i)
        touch(i, {3.2f, 1.6f});
    expect(std::ranges::find(trail.samples(), 240, &GrassTrail::Sample::tick) != trail.samples().end(),
           "Standing still must not refresh the approach to the stopping point");
    trail.update(351, standardBallRadius, FloorContact{BoardMaterial::Grip, 1.f, {3, 1}});
    touch(352, {2, 1});
    expect(trail.samples().back().start, "Grass after gravel starts a separate stroke");
    trail.update(352 + GrassTrail::lifetimeTicks - 1, standardBallRadius, {});
    expect(trail.samples().size() == 1, "The last footprint recovers for three simulation seconds");
    trail.update(352 + GrassTrail::lifetimeTicks, standardBallRadius, {});
    expect(trail.samples().empty(), "No footprint survives the recovery period");
    for (unsigned i = 0; i < 100; ++i)
    {
        touch(800 + 2 * i, {float(i), 0});
        trail.update(801 + 2 * i, standardBallRadius, {});
    }
    expect(trail.samples().size() == GrassTrail::capacity &&
               std::ranges::all_of(trail.samples(), &GrassTrail::Sample::start),
           "Even when full, disconnected prints cannot become a continuous line");

    LevelDefinition level;
    BoardSimulation ride(level);
    steps(ride, 48, {1, 0});
    const auto takeoff = ride.frame().tick;
    ride.step({}, 0, {}, ride.hopSpeed());
    steps(ride, 30);
    expect(!ride.frame().floorContact && !ride.frame().grassTrail.samples().empty() &&
               ride.frame().grassTrail.samples().back().tick == takeoff,
           "Airborne travel leaves no marks after takeoff");
    bool stamped = false;
    for (int i = 0; i < 120 && !ride.frame().floorContact; ++i)
    {
        ride.step({}, 0);
        const auto marks = ride.frame().grassTrail.samples();
        if (!marks.empty() && marks.back().tick == ride.frame().tick && !ride.frame().floorContact)
            stamped |= marks.back().start;
    }
    expect(stamped && ride.frame().floorContact, "A brief landing before rebound leaves a separate mark");
    ride.restartWithPhysics(level.physicsSettings());
    expect(ride.frame().grassTrail.samples().size() == 1 &&
               ride.frame().grassTrail.samples().front().point == level.start,
           "Restarting with physics edits leaves only the new spawn contact");
    steps(ride, 60, {1, 0});
    steps(ride, 1600);
    const auto rest = ride.frame().grassTrail.samples();
    expect(rest.size() == 1 && rest.front().start && rest.front().tick == ride.frame().tick,
           "After the approach has recovered only the footprint under the resting ball remains");
}

void floorPatternChecks()
{
    using namespace vt;
    auto prototype = makePrototypeLevel();
    BoardSimulation board(prototype);
    const auto& patch = prototype.materialRegions.front();
    expect(board.mesh()->materialAt(BoardSurface::Floor, {patch.center, 0}) == BoardMaterial::Grip &&
               board.mesh()->materialAt(BoardSurface::Floor, {prototype.start, 0}) == BoardMaterial::Smooth,
           "The starting layout has a repeatable comparison patch");

    int coveredGravel = 0;
    bool smoothStone = true;
    for (std::uint32_t seed = 0; seed < 32; ++seed)
    {
        const auto layout = makeRandomLevel(seed);
        const BoardMesh generated(layout);
        for (const auto& altar : layout.altars())
            for (int i = 0; i < 64; ++i)
            {
                const float angle = .4f * float(i);
                const float distance = altar.radius * altar.rim * (float(i) + .5f) / 65;
                const auto p = altar.center + distance * glm::vec2(std::cos(angle), std::sin(angle));
                coveredGravel += generated.floorPattern().roughAt(p);
                smoothStone &= generated.materialAt(BoardSurface::Floor, {p, 0}) != BoardMaterial::Grip;
            }
    }
    expect(coveredGravel > 0 && smoothStone, "Altar stone hides the friction of gravel under it");

    float lowest = 1, highest = 0;
    for (std::uint32_t seed = 0; seed < 16; ++seed)
    {
        auto layout = makeRandomLevel(seed);
        board.reset(layout);
        const auto mesh = board.mesh();
        const auto profiles = mesh->wallNormals();
        const auto first = mesh->vertices().size() - profiles.size();
        bool outward = true;
        for (const auto& t : mesh->triangles())
        {
            if (t.surface == BoardSurface::WallTop)
                outward &= t.normal.z > .999f;
            if (t.vertices[0] < first)
                continue;
            const auto [a, b, c] = t.vertices;
            outward &= glm::dot(t.normal, glm::vec3(profiles[a - first] + profiles[b - first] +
                                                    profiles[c - first])) >= -.005f;
        }
        expect(outward, "Generated wall profiles must face outward at tight junctions");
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
    overridden.materialRegions[0] = {BoardSurface::Floor, {0, 0}, 40, BoardMaterial::Smooth};
    const BoardMesh overrideMesh(overridden);
    bool found = false;
    for (auto vertex : original.vertices())
        if (original.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Grip)
        {
            found = true;
            expect(overrideMesh.materialAt(BoardSurface::Floor, vertex) == BoardMaterial::Smooth,
                   "Authored regions override generated patches");
            break;
        }
    expect(found, "The override test must actually find generated rough floor");
    std::printf("Generated rough floor over 16 layouts: %.1f to %.1f percent\n", 100 * lowest, 100 * highest);
}

void gardenChecks()
{
    using namespace vt;
    LevelDefinition level;
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{0, -2}, {0, 1}}};
    level.maze = maze;
    level.materialRegions[0] = {BoardSurface::Floor, {-2, 0}, .6f, BoardMaterial::Grip};
    level.holes.push_back({{2, 0}, .7f});
    const BoardMesh mesh(level);
    constexpr float radius = .5f;
    expect(!mesh.clearSmoothFloor({.75f, 0}, radius) && !mesh.clearSmoothFloor({0, 1.75f}, radius) &&
               mesh.clearSmoothFloor({0, 2}, radius),
           "A plant must clear the fillet on the side and around the rounded end of a wall");
    expect(!mesh.clearSmoothFloor({-2, 1}, radius) && !mesh.clearSmoothFloor({2, 1}, radius) &&
               !mesh.clearSmoothFloor({3.4f, 0}, radius) && mesh.clearSmoothFloor({3.3f, 0}, radius) &&
               mesh.clearSmoothFloor({-2, 1.2f}, radius),
           "Roots on grass still need room for the whole group near gravel, pits and the perimeter");
    const float margin = GardenGrid::gravelMargin;
    expect(!mesh.clearSmoothFloor({-2, 1.1f + .5f * margin}, radius, margin) &&
               mesh.clearSmoothFloor({-2, 1.11f + margin}, radius, margin) &&
               mesh.clearSmoothFloor({2, 1.21f}, radius, margin),
           "Only gravel needs the extra space for loose edge stones and the soil blend");
    expect(mesh.materialAt(BoardSurface::Floor, {-2, .61f, 0}) == BoardMaterial::Smooth &&
               mesh.materialAt(BoardSurface::Floor, {-2, .59f, 0}) == BoardMaterial::Grip,
           "The visual transition preserves the physical boundary of an authored patch");

    LevelDefinition pads;
    pads.halfSize = {8, 8};
    pads.checkpoints[0] = {{0, 0}, .77f};
    pads.checkpoints[1].center = {-2, 1};
    const BoardMesh paved(pads);
    expect(paved.clearSmoothFloor({-2, 1}, .1f), "Disabled checkpoints reserve no garden space");
    for (const auto& site : pads.altars())
    {
        if (site.radius == 0)
            continue;
        const auto tip = site.center + glm::vec2(site.outerRadius(), 0);
        expect(!paved.clearSmoothFloor(tip + glm::vec2(.09f, 0), .1f) &&
                   paved.clearSmoothFloor(tip + glm::vec2(.12f, 0), .1f),
               "A whole flower cluster must clear the arrow tip, even on a flat pad");
    }

    const auto layout = makeRandomLevel(913);
    const BoardMesh generated(layout);
    const GardenGrid garden(generated);
    int flowers = 0;
    bool valid = true;
    for (const auto& group : garden.groups)
    {
        if (group.z == 0)
            continue;
        const glm::vec2 center(group);
        const float reach = .48f * group.z;
        for (const auto& site : layout.altars())
            valid &= glm::distance(center, site.center) > site.outerRadius() + reach;
        if (std::uint32_t(group.w) & 8u)
            ++flowers;
        for (const auto& edge : generated.wallOutline())
            valid &= distanceTo(center, edge) > reach + MazeLayout::fillet;
        valid &= glm::all(glm::lessThan(glm::abs(center) + reach + MazeLayout::fillet, generated.halfSize()));
        for (int y = -4; y <= 4; ++y)
            for (int x = -4; x <= 4; ++x)
                valid &= !generated.floorPattern().roughAt(center + glm::vec2(x, y) * ((reach + margin) / 4));
    }
    expect(valid && flowers > 0, "Generated flowers keep their entire projected footprint on the lawn");
    expect(garden.groups == GardenGrid(generated).groups,
           "Rebuilding the same layout keeps the same flowers");
}

void boardAccelerationChecks()
{
    vt::LevelDefinition level;
    vt::BoardSimulation board(level);
    const float rest = board.frame().ball.position.z;
    for (int i = 0; i < 6; ++i)
        board.step({}, 25, {0, 0, 17});
    expect(std::abs(board.frame().ball.position.z - rest) < .0002f && board.frame().floorContact,
           "Upward board acceleration loads the floor without bouncing a resting ball");
    for (int i = 0; i < 12; ++i)
        board.step({}, 25, {0, 0, -17});
    expect(board.frame().ball.position.z > rest + .03f && board.frame().ball.velocity.z > .65f &&
               !board.frame().floorContact,
           "When the board accelerates down faster than gravity the ball separates from the floor");
    for (int i = 0; i < 180; ++i)
        board.step({}, 25);
    expect(board.frame().floorContact && std::abs(board.frame().ball.position.z - rest) < .0002f,
           "After the shove gravity and contacts settle the ball again");
    board.step({}, 25, {}, 100.f);
    float assistedPeak = 0;
    for (int i = 0; i < 180; ++i)
    {
        board.step({}, 25);
        assistedPeak = std::max(assistedPeak, board.frame().riseAboveSupport);
    }
    expect(assistedPeak > 1.4f * level.ball.radius && assistedPeak <= 1.5f * level.ball.radius,
           "assisted speed alone has a bounded height above takeoff");
    board.step({}, 25, {}, 2.f);
    const float launchVelocity = board.frame().ball.velocity.z;
    board.step({}, 25, {}, 4.f);
    expect(!board.frame().floorContact && board.frame().ball.velocity.z < launchVelocity,
           "another flick in flight cannot relaunch the ball");
    board.step({}, 25, {4, 0, 0});
    expect(board.frame().ball.velocity.x < 0 && board.frame().tiltRadians == glm::vec2(0),
           "Translating the board right moves the ball left without tilting the board");

    for (float radius : {.15f, .40f, .60f})
    {
        level.ball.radius = radius;
        board.reset(level);
        board.step({}, 25, {}, board.hopSpeed());
        float peak = 0;
        for (int i = 0; i < 180; ++i)
        {
            board.step({}, 25, {}, i == 12 ? board.hopSpeed() : 0.f);
            peak = std::max(peak, board.frame().riseAboveSupport);
        }
        expect(peak > 1.4f * radius && peak <= 1.5f * radius && board.frame().floorContact,
               "a button hop scales with radius and an airborne press cannot boost it");
    }
}

void meshChecks()
{
    auto level = vt::makePrototypeLevel();
    const vt::BoardMesh mesh(level);
    const auto vertices = mesh.vertices();
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::set<Edge> floorEdges;
    std::set<Edge> lipEdges;
    double floorArea = 0;
    for (const auto& triangle : mesh.triangles())
    {
        const auto& v = triangle.vertices;
        const auto a = vertices[v[0]], b = vertices[v[1]], c = vertices[v[2]];
        if (triangle.surface == vt::BoardSurface::Floor)
        {
            expect(triangle.normal.z > .5f, "The floor triangles face up");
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
        const auto shaft =
            mesh.candidates({hole.center - glm::vec2(hole.radius, 0), vt::lavaHeight - 1.f},
                            {hole.center + glm::vec2(hole.radius, 0), vt::lavaHeight - 1.f}, radius);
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
               surface->materialAt(vt::BoardSurface::Floor, {0, 1, 0}) == vt::BoardMaterial::Smooth &&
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

void cupEntryChecks()
{
    using namespace vt;
    const auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    for (float speed : {1.5f, 2.f})
    {
        const glm::vec2 approach = level.goal - glm::vec2(level.goalRadius + .12f, 0);
        BallState ball;
        ball.position = {approach, mesh.floorHeight(approach) + level.ball.radius};
        ball.velocity = {speed, 0, 0};
        ball.angularVelocity = {0, speed / level.ball.radius, 0};
        bool entered = false, exited = false;
        for (int tick = 0; tick < 840; ++tick)
        {
            advanceBall(mesh, level, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
            const float offset = glm::distance(glm::vec2(ball.position), level.goal);
            entered |= offset < level.goalRadius;
            exited |= entered && offset > level.goalRadius;
            if (exited)
                break;
        }
        if (speed < 2.f)
            expect(entered && !exited &&
                       glm::distance(glm::vec2(ball.position), level.goal) < .28f * level.goalRadius &&
                       glm::length(ball.velocity) < .16f,
                   "The cup settles a moderate approach on a level board");
        else
            expect(exited && ball.position.x > level.goal.x,
                   "A fast approach still exits across the far lip");
    }
}

void cupSeamChecks()
{
    using namespace vt;
    const auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    const glm::vec2 approach = level.goal - glm::vec2(level.goalRadius + .12f, 0);
    BallState ball;
    ball.position = {approach, level.ball.radius};
    ball.velocity = {2, 0, 0};
    ball.angularVelocity = {0, 2 / level.ball.radius, 0};

    bool crossedCenter = false, supported = false;
    int supportedSteps = 0;
    float seamImpulse = 0;
    for (int tick = 0; tick < 100 && !crossedCenter; ++tick)
    {
        const auto distance = glm::distance(glm::vec2(ball.position), level.goal);
        const auto contacts = advanceBall(mesh, level, ball, {0, 0, -9.81f}, BoardSimulation::stepSeconds);
        if (distance < .65f * level.goalRadius && supported)
        {
            ++supportedSteps;
            seamImpulse = std::max(seamImpulse, contacts.impactImpulse);
        }
        supported = contacts.floor.has_value();
        crossedCenter = ball.position.x >= level.goal.x;
    }
    expect(crossedCenter && supportedSteps >= 4 && seamImpulse == 0,
           "A rolling ball crosses the supported cup faces without reporting an impact");
}

void boardVisualChecks()
{
    using namespace vt;
    constexpr float shortGap = .158f;
    const float idle = beaconHeight(shortGap, 0.f);
    const float active = beaconHeight(shortGap, 1.f);
    expect(0.f < idle && idle < active && active < shortGap, "Beacons fit below low glass at any progress");
    expect(beaconHeight(0.f, 0.f) == 0.f && beaconHeight(-.1f, 1.f) == 0.f,
           "No inverted beacon when the base reaches the glass");
    expect(std::abs(beaconHeight(2.f, 0.f) - 1.70f) < .0001f &&
               std::abs(beaconHeight(2.f, 1.f) - 1.90f) < .0001f,
           "Standard beacons retain their idle and active clearances");

    auto level = makePrototypeLevel();
    BoardMesh mesh(level);
    const auto normals = floorShadingNormals(mesh);
    bool smooth = false, unit = true;
    for (const auto& tri : mesh.triangles())
        if (tri.surface == BoardSurface::Floor)
            for (auto index : tri.vertices)
            {
                unit &= std::abs(glm::length(normals[index]) - 1.f) < .0001f && normals[index].z > 0;
                smooth |= glm::distance(normals[index], tri.normal) > .05f;
            }
    expect(unit && smooth, "Curved floor lighting uses shared unit normals independent of collision faces");
    level.holes = {};
    std::vector<BoardVertex> glow;
    appendLavaGlow(glow, level.holes);
    expect(glow.empty(), "Disabled holes emit no geometry");
    level.holes.push_back({{.3f, -.2f}, .8f});
    appendLavaGlow(glow, level.holes);
    bool inside = true, upright = false;
    for (const auto& vertex : glow)
        if (vertex.materialPoint.y >= 0)
        {
            inside &= glm::distance(glm::vec2(vertex.position), level.holes[0].center) <=
                          level.holes[0].radius * throatScale + .0001f &&
                      vertex.position.z >= lavaHeight && vertex.position.z < 0;
            upright |= vertex.materialPoint.y == 1 && vertex.position.z > lavaHeight + .25f;
        }
    expect(inside && upright, "The crack curtains have height and stay inside the shaft below its rim");

    LevelDefinition uneven;
    uneven.terrain = {2, 8};
    uneven.holes = {{{1.f, .5f}, .9f}, {{-2, 0}, 0}};
    const BoardDrawing drawing(std::make_shared<BoardMesh>(uneven));
    const auto& hole = uneven.holes.front();
    expect(drawing.heatSources.size() == 1, "Only open pits produce hot air");
    if (!drawing.heatSources.empty())
    {
        const auto& source = drawing.heatSources.front();
        expect(source.radius == hole.radius && glm::vec2(source.mouth) == hole.center &&
                   std::abs(source.mouth.z) > .001f && std::abs(source.mouth.z) <= uneven.terrain.amplitude(),
               "The heat source follows the elevated rim on rough terrain");
        const LavaLightGrid grid(uneven.halfSize, drawing.heatSources);
        const glm::vec4 disk(hole.center, source.mouth.z - holeBevelDepth, hole.radius);
        expect(!grid.disks.empty() && std::all_of(grid.disks.begin(), grid.disks.end(),
                                                  [disk](glm::vec4 d) { return d == disk; }),
               "Light and hot air share the same pit and terrain elevation");
    }

    const HeatSource lights[] = {{{-1, 0, 0}, .8f}, {{1, 0, .4f}, .8f}};
    const LavaLightGrid bins({16, 8}, lights);
    constexpr int side = LavaLightGrid::side;
    const auto center = bins.ranges[(side / 2) * side + side / 2];
    expect(center.y == 2 && center.x + center.y <= bins.disks.size() && bins.disks[center.x].x == -1 &&
               bins.disks[center.x + 1].x == 1,
           "Overlapping light ranges keep both disks in the same bin");
    expect(bins.ranges.front().y == 0 && bins.ranges.back().y == 0, "Distant tiles skip all lava lighting");
    const LavaLightGrid empty({4, 5}, {});
    expect(empty.disks.empty() && std::all_of(empty.ranges.begin(), empty.ranges.end(),
                                              [](glm::uvec2 range) { return range == glm::uvec2(0); }),
           "A board without holes has a valid empty light grid");
}

void localReliefChecks()
{
    using namespace vt;
    LevelDefinition level;
    level.halfSize = {6, 6};
    level.terrain = {2, TerrainSettings::minScale};
    level.floorPatternSeed = 41;
    const BoardMesh plain(level);
    auto larger = level;
    larger.halfSize *= 2.f;
    const BoardMesh expanded(larger);
    float extentError = 0;
    for (int i = -4; i < 5; ++i)
        for (int j = -4; j < 5; ++j)
        {
            const glm::vec2 p{i + .11f, j + .07f};
            extentError = std::max(extentError, std::abs(plain.floorHeight(p) - expanded.floorHeight(p)));
        }
    expect(extentError < .0001f, "Expanding the arena preserves local relief at the same world coordinates");

    level.start = {-2, 1};
    level.startHeight = .16f;
    level.goal = {2, 1};
    level.goalDepth = .24f;
    level.checkpoints[0] = {{0, -2}, .65f};
    const BoardMesh uncut(level);
    level.holes.push_back({{0, 0}, .75f});
    const BoardMesh carved(level);
    const glm::vec2 pad = level.checkpoints[0].center;
    expect(std::abs(carved.floorHeight(level.start) - plain.floorHeight(level.start) - level.startHeight) <
                   .001f &&
               std::abs(carved.floorHeight(level.goal) - plain.floorHeight(level.goal) + level.goalDepth) <
                   .001f &&
               std::abs(carved.floorHeight(pad + glm::vec2(.30f, 0)) - plain.floorHeight(pad)) < .001f &&
               std::abs(plain.floorHeight(pad)) > .01f,
           "The summit, cup and level checkpoint are built on their local terrain elevation");

    float minRim = standardBallRadius, maxRim = -standardBallRadius, rimError = 0;
    int rimPoints = 0;
    float groundError = 0;
    for (const auto& tri : carved.triangles())
    {
        if (tri.surface != BoardSurface::Floor)
            continue;
        const auto [a, b, c] = tri.vertices;
        const auto centroid = (carved.vertices()[a] + carved.vertices()[b] + carved.vertices()[c]) / 3.f;
        if (glm::length(glm::vec2(centroid)) < 1.2f)
            groundError = std::max(groundError, std::abs(centroid.z - uncut.floorHeight(centroid)));
    }
    expect(groundError < .0001f, "A pit preserves the terrain planes all the way to its rim");
    bool submerged = true;
    for (const auto& tri : carved.triangles())
        for (auto index : tri.vertices)
        {
            const auto v = carved.vertices()[index];
            if (tri.surface == BoardSurface::Lava)
                submerged &= v.z == lavaHeight;
            if (tri.surface != BoardSurface::Hole || std::abs(glm::length(glm::vec2(v)) - .75f) > .001f)
                continue;
            ++rimPoints;
            minRim = std::min(minRim, v.z);
            maxRim = std::max(maxRim, v.z);
            // The lip must follow the actual triangle the ball used before the cut.
            const float expected = uncut.floorHeight(glm::vec2(v));
            rimError = std::max(rimError, std::abs(v.z - expected));
        }
    expect(rimPoints > 60 && maxRim - minRim > .08f && rimError < .0001f && submerged,
           "The hole cuts the hillside at its natural elevation above a common level lava surface");
}

void altarChecks()
{
    using namespace vt;
    auto level = makePrototypeLevel();
    level.holes.clear();
    level.floorPatternSeed = 412;
    level.halfSize = {8, 8};
    level.start = {-4, -4};
    level.goal = {4, -4};
    level.checkpoints[0].center = {-4, 4};
    level.checkpoints[1].center = {4, 4};
    for (const float relief : {0.f, 2.f})
    {
        level.terrain = {relief, TerrainSettings::minScale};
        const BoardMesh mesh(level);
        // Keep the reference floor's legacy start/goal grading far from all four cuts.
        LevelDefinition original;
        original.halfSize = level.halfSize;
        original.floorPatternSeed = level.floorPatternSeed;
        original.terrain = level.terrain;
        original.start = {-1, 0};
        original.goal = {1, 0};
        const BoardMesh uncut(original);
        const auto sites = level.altars();
        const auto pad = sites[2];
        int padFaces = 0;
        bool local = true;
        for (const auto& t : mesh.triangles())
        {
            if (t.surface != BoardSurface::Floor)
                continue;
            bool onPad = true;
            for (const auto index : t.vertices)
            {
                const glm::vec2 p = mesh.vertices()[index];
                onPad &= glm::distance(p, pad.center) <= pad.socketRadius() + .0001f;
                if (relief > 0 &&
                    std::ranges::none_of(
                        sites, [&](const auto& site)
                        { return glm::distance(p, site.center) <= site.socketRadius() + .0001f; }))
                {
                    constexpr float step = .5f * standardBallRadius;
                    local &= glm::distance(p, glm::round(p / step) * step) < .0001f;
                }
            }
            padFaces += onPad;
        }
        expect(local, "The socket does not extend rows across the surrounding terrain");
        expect(padFaces > 0 && padFaces < 400,
               "The level checkpoint and apron need only a few terrain-sized courses");
        using Edge = std::pair<std::uint32_t, std::uint32_t>;
        std::map<Edge, std::vector<glm::vec3>> edges;
        for (const auto& tri : mesh.triangles())
            if (tri.surface == BoardSurface::Floor)
                for (int j = 0; j < 3; ++j)
                    edges[std::minmax(tri.vertices[j], tri.vertices[(j + 1) % 3])].push_back(tri.normal);

        for (const auto& site : level.altars())
        {
            const float rim = site.radius * site.rim, cut = site.socketRadius();
            float low = 1e3f, high = -1e3f, cutLow = 1e3f, cutHigh = -1e3f;
            float rimDot = 1.f, cutDot = 1.f, minUp = 1.f;
            int rimEdges = 0, cutEdges = 0;
            for (const auto& [edge, normals] : edges)
            {
                const auto a = mesh.vertices()[edge.first], b = mesh.vertices()[edge.second];
                const float r = glm::distance(site.center, glm::vec2(a)),
                            s = glm::distance(site.center, glm::vec2(b));
                if (std::min(r, s) > cut + .01f)
                    continue;
                expect(normals.size() == 2, "Every altar and apron edge is shared by two floor faces");
                if (normals.size() != 2)
                    continue;
                const float cosine = glm::dot(normals[0], normals[1]);
                if (std::min(r, s) >= rim - .00001f && std::max(r, s) <= cut + .002f)
                    minUp = std::min({minUp, normals[0].z, normals[1].z});
                if (std::abs(r - rim) < 1e-5f && std::abs(s - rim) < 1e-5f)
                {
                    ++rimEdges;
                    low = std::min(low, a.z);
                    high = std::max(high, a.z);
                    rimDot = std::min(rimDot, cosine);
                }
                // A cut chord stays within its sagitta of the circle.
                if (std::abs(r - cut) < .005f && std::abs(s - cut) < .005f)
                {
                    ++cutEdges;
                    cutLow = std::min(cutLow, a.z);
                    cutHigh = std::max(cutHigh, a.z);
                    cutDot = std::min(cutDot, cosine);
                }
            }
            expect(rimEdges >= 24 && rimEdges <= 48 && cutEdges >= rimEdges && high - low < .0001f,
                   "The circular stone rim stays level along the entire cut");
            constexpr int samples = 512;
            float mean = 0;
            glm::vec2 moment(0);
            for (int i = 0; i < samples; ++i)
            {
                const float angle = glm::two_pi<float>() * (i + .5f) / samples;
                const glm::vec2 direction(std::cos(angle), std::sin(angle));
                const float h = uncut.floorHeight(site.center + cut * direction);
                mean += h / samples;
                moment += direction * h / float(samples);
            }
            expect(std::abs(low - site.rise() - mean) < .0001f,
                   "The plinth sits at the mean height of the original cut circumference");
            if (glm::length(moment) > .02f)
                expect(cutHigh - cutLow > .05f * cut,
                       "The outer edge retains a measurable tilt on a hillside");
            expect(std::min(rimDot, cutDot) > std::cos(glm::radians(1.f)),
                   "The stone and terrain joins stay within one degree");
            expect(minUp > std::cos(glm::radians(20.f)),
                   "The approach leaves room for rolling resistance under a 25 degree tilt");
            if (relief == 0)
                expect(std::abs(low - site.rise()) < .0001f &&
                           std::max(std::abs(cutLow), std::abs(cutHigh)) < .0001f,
                       "A flat approach meets the floor without a step");
            else
                expect(cutHigh - cutLow > .001f, "A cut in rough ground retains a varying edge height");
        }
    }
}

void terrainChecks()
{
    using namespace vt;
    auto level = makeRandomLevel(41);
    BoardSimulation board(level);
    const auto flat = board.mesh();
    const auto sites = level.altars();
    expect(std::abs(flat->floorHeight(level.start) - sites[0].rise() - level.startHeight) < .001f &&
               std::abs(flat->floorHeight(level.goal) - sites[1].rise() + level.goalDepth) < .001f &&
               flat->maxTerrainSlope() < .01f,
           "Zero background relief preserves the authored start hill and goal bowl");
    expect(flat->materialAt(BoardSurface::Floor, {level.goal, 0}) == BoardMaterial::Cup,
           "The goal bottom has a braking material independent of background roughness");
    expect(flat->materialAt(BoardSurface::Floor, {level.goal + glm::vec2(.79f * level.goalRadius, 0), 0}) ==
                   BoardMaterial::Cup &&
               flat->materialAt(BoardSurface::Floor, {level.goal + glm::vec2(.81f * level.goalRadius, 0),
                                                      0}) != BoardMaterial::Cup,
           "The braking material covers the inner eighty percent of the cup radius");
    steps(board, 120);
    expect(glm::distance(glm::vec2(board.frame().ball.position), level.start) < .001f,
           "A neutral ball stays on the small summit until input moves it");

    auto settings = level.physicsSettings();
    settings.terrain = {1, 8};
    board.restartWithPhysics(settings);
    const auto medium = board.mesh();
    settings.terrain.relief = 2;
    board.restartWithPhysics(settings);
    const auto strong = board.mesh();
    expect(medium != strong && medium->vertices().size() == strong->vertices().size() &&
               flat->floorPattern().samples() == strong->floorPattern().samples() &&
               board.level().start == level.start && board.level().checkpoints == level.checkpoints,
           "Changing relief preserves layout, surface materials and sampling positions");
    float low = 0, high = 0, scalingError = 0;
    bool finiteNormals = true, uniformWalls = true;
    std::array<float, 4> tops{};
    for (const auto& triangle : strong->triangles())
    {
        finiteNormals &=
            std::isfinite(triangle.normal.z) && std::abs(glm::length(triangle.normal) - 1) < .001f;
        for (auto index : triangle.vertices)
        {
            const auto v = strong->vertices()[index];
            if (triangle.surface == BoardSurface::Floor &&
                glm::distance(glm::vec2(v), level.start) > level.startRadius &&
                glm::distance(glm::vec2(v), level.goal) > level.goalRadius)
            {
                // Only the terrain scales. The fixed plinth and its approach keep their thickness.
                float rise = 0;
                for (const auto& site : sites)
                {
                    float distance = glm::distance(glm::vec2(v), site.center);
                    if (distance >= site.socketRadius())
                        continue;
                    float t =
                        glm::clamp((distance / site.radius - site.rim) / AltarSite::apronWidth, 0.f, 1.f);
                    rise = site.rise() * (1.f - t * t * t * (10.f + t * (6.f * t - 15.f)));
                }
                low = std::min(low, v.z - rise);
                high = std::max(high, v.z - rise);
                scalingError =
                    std::max(scalingError, std::abs((v.z - rise) - 2 * (medium->vertices()[index].z - rise)));
            }
            if (triangle.surface == BoardSurface::WallTop)
                uniformWalls &= v.z == level.wallHeight;
            if (triangle.surface >= BoardSurface::West && triangle.surface <= BoardSurface::North)
            {
                auto& top = tops[std::size_t(triangle.surface) - std::size_t(BoardSurface::West)];
                top = std::max(top, v.z);
            }
        }
    }
    expect(finiteNormals && scalingError < .0001f && std::abs(low + standardBallRadius) < .001f &&
               std::abs(high - standardBallRadius) < .001f,
           "Doubling relief doubles the same background heights up to the specified crest and trough");
    expect(uniformWalls && std::ranges::all_of(tops, [&](float z) { return z == level.wallHeight; }) &&
               level.wallHeight - high >= 4 * standardBallRadius - .001f,
           "All four walls have one top elevation at least four standard radii above every crest");
    expect(strong->maxTerrainSlope() > medium->maxTerrainSlope() && strong->maxTerrainSlope() < 60,
           "The applied slope readout responds to actual terrain gradients");
    bool safe = true;
    for (const auto& pad : level.checkpoints)
        for (float delta : {-.75f, 0.f, .75f})
            safe &= std::abs(strong->floorHeight(pad.center + glm::vec2(delta * pad.radius, 0)) -
                             strong->floorHeight(pad.center)) < .002f;
    expect(safe, "Checkpoint respawn pads stay level at full relief");
    settings.terrain.scale = 32;
    board.restartWithPhysics(settings);
    float different = 0;
    for (int y = -8; y <= 8; ++y)
        for (int x = -6; x <= 6; ++x)
            different += std::abs(strong->floorHeight({x + .13f, y + .23f}) -
                                  board.mesh()->floorHeight({x + .13f, y + .23f}));
    expect(different > 1 && board.mesh()->floorPattern().samples() == strong->floorPattern().samples(),
           "Feature size changes the terrain while keeping the floor finish map");
    board.reset(level);
    settings.terrain.scale = 8;
    board.restartWithPhysics(settings);
    expect(std::equal(board.mesh()->vertices().begin(), board.mesh()->vertices().end(),
                      strong->vertices().begin(), strong->vertices().end()),
           "Reapplying relief and feature size reproduces the mesh exactly");

    auto shortWaves = makeRandomLevel(10);
    shortWaves.terrain = {2, TerrainSettings::minScale};
    expect(BoardMesh(shortWaves).maxTerrainSlope() < 65.f,
           "A near-tangent hole at the shortest wavelength does not create an artificial 80-degree slope");

    for (const float relief : {0.f, 2.f})
    {
        auto route = makePrototypeLevel();
        route.terrain = {relief, 8};
        board.reset(route);
        bool visited = true;
        for (std::size_t i = 0; i < route.checkpoints.size(); ++i)
        {
            for (int tick = 0; tick < 1200 && board.frame().activeCheckpoint != i; ++tick)
            {
                const auto& ball = board.frame().ball;
                const glm::vec2 command =
                    (route.checkpoints[i].center - glm::vec2(ball.position)) - glm::vec2(ball.velocity);
                board.step(command, 35);
            }
            visited &= board.frame().activeCheckpoint == i;
        }
        for (int tick = 0; tick < 1800 && board.frame().goal != GoalState::Complete; ++tick)
        {
            const auto& ball = board.frame().ball;
            board.step((route.goal - glm::vec2(ball.position)) - glm::vec2(ball.velocity), 35);
        }
        expect(visited && board.frame().goal == GoalState::Complete && board.frame().respawns == 0,
               "Normal tilt can visit both checkpoints and settle in the authored cup on flat and maximum "
               "terrain");
    }

    LevelDefinition enclosure;
    enclosure.halfSize = {4, 4};
    enclosure.start = {0, 0};
    enclosure.goal = {-2.8f, 2.8f};
    enclosure.ball.radius = .60f;
    enclosure.terrain = {2, 8};
    board.reset(enclosure);
    for (const auto direction :
         {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1), glm::vec2(1, 1)})
    {
        board.reset(enclosure);
        bool inside = true;
        for (int i = 0; i < 300; ++i)
        {
            board.step(direction, 60);
            inside &= glm::all(
                glm::lessThanEqual(glm::abs(glm::vec2(board.frame().ball.position)) + enclosure.ball.radius,
                                   enclosure.halfSize + glm::vec2(.001f)));
        }
        expect(inside && glm::dot(glm::vec2(board.frame().ball.position), glm::normalize(direction)) > 3,
               "At maximum relief and tilt the large ball reaches the perimeter and stays inside");
    }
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

    // A wall can impart English to the ball. On level ground either spin direction
    // must decay under load even when the contact point has no linear slip.
    for (float sign : {-1.f, 1.f})
    {
        BallState top;
        top.position = {0, -4, level.ball.radius};
        top.angularVelocity.z = sign * 8.f;
        bool dissipative = true;
        int stopped = 0;
        for (int tick = 1; tick <= 600; ++tick)
        {
            const float before = sign * top.angularVelocity.z;
            advanceBall(plane, level, top, gravity, dt);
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
        frictionless.ball.material = {0, 0, 0, 0};
        frictionless.surfaces[0] = {0, 0, 0, 0};
        BallState top;
        top.position = {0, -4, level.ball.radius};
        top.angularVelocity.z = 8;
        for (int tick = 0; tick < 120; ++tick)
            advanceBall(plane, frictionless, top, gravity, dt);
        expect(top.angularVelocity.z == 8.f, "A frictionless contact conserves normal spin");
    }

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
    expect(floor && grip && floor->material == BoardMaterial::Smooth &&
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
    const auto kineticEnergy = [&](const BallState& body)
    {
        const float inertia =
            level.ball.mass * level.ball.inertiaRatio * level.ball.radius * level.ball.radius;
        return .5f * (level.ball.mass * glm::dot(body.velocity, body.velocity) +
                      inertia * glm::dot(body.angularVelocity, body.angularVelocity));
    };
    const float energyBeforeImpact = kineticEnergy(impact);
    advanceBall(plane, level, impact, {}, dt);
    expect(kineticEnergy(impact) <= energyBeforeImpact && std::abs(impact.angularVelocity.z - 2.f) > .1f,
           "A glancing wall impact transfers spin without gaining kinetic energy");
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
    // The support point of the rounded corner is a real convex vertex of the sweep.
    const glm::vec3 diagonal = glm::normalize(glm::vec3(1));
    const auto vertex =
        *std::ranges::max_element(plane.vertices(), {}, [&](glm::vec3 p) { return glm::dot(p, diagonal); });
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
        level.holes = {{{0, 0}, radius}};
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
    route.holes.push_back({{0, 0}, .56f});
    route.checkpoints[0] = {{1.65f, 0}, .78f};
    BoardSimulation run(route);
    unsigned airborneCheckpointTicks = 0;
    bool crossed = false;
    for (int i = 0; i < 600 && !crossed; ++i)
    {
        const auto x = run.frame().ball.position.x;
        run.step(x < -.65f ? glm::vec2(1, 0) : glm::vec2(0), 25);
        const auto& frame = run.frame();
        if (glm::distance(glm::vec2(frame.ball.position), route.checkpoints[0].center) <
                route.checkpoints[0].captureRadius() &&
            frame.ball.position.z > route.ball.radius + .01f)
        {
            ++airborneCheckpointTicks;
            expect(frame.checkpointHold == 0 && !frame.chargingCheckpoint && !frame.activeCheckpoint,
                   "Crossing a checkpoint in the air never charges it");
        }
        crossed = frame.ball.position.x > 2.5f && frame.ball.position.z <= route.ball.radius + .001f;
    }
    expect(airborneCheckpointTicks >= captureDurationTicks && crossed && !run.frame().falling &&
               !run.frame().respawns,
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
    nearHole.holes.push_back({{0, 0}, .9f});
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
void wallProfileChecks()
{
    using namespace vt;
    LevelDefinition level;
    level.start = {-.35f, -1.5f};
    level.startRadius = .96f;
    level.startHeight = .32f;
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{0, -level.halfSize.y - 2}, {0, 3}}, {{0, 0}, {2, 0}}, {{1, 3}, {3, level.halfSize.y}}};
    level.maze = maze;
    const BoardDrawing drawing(std::make_shared<BoardMesh>(level));
    const auto& mesh = *drawing.mesh;
    for (const auto surface : {BoardSurface::West, BoardSurface::East, BoardSurface::North,
                               BoardSurface::South, BoardSurface::InnerWall, BoardSurface::WallTop})
    {
        const auto range = drawing.ranges[std::size_t(surface)];
        bool ground = false, transition = false, bare = true;
        for (std::size_t i = range.first; i < range.first + range.count; ++i)
        {
            const auto& vertex = drawing.vertices[i];
            ground |= vertex.opacity == 1;
            transition |= vertex.opacity > 0 && vertex.opacity < 1;
            if (vertex.position.z >= level.wallHeight - MazeLayout::crownRadius || vertex.normal.z <= 0)
                bare &= vertex.opacity == 0;
        }
        expect(range.count && bare && (surface == BoardSurface::WallTop || (ground && transition)),
               "Garden coverage fades up every bank and leaves upright walls and crowns bare");
    }
    const auto floorNear = [&](glm::vec2 p)
    {
        const auto nearby = mesh.candidates({p, -1}, {p, 1}, .001f);
        return std::any_of(nearby.begin(), nearby.end(),
                           [&](auto i) { return mesh.triangles()[i].surface == BoardSurface::Floor; });
    };
    expect(!floorNear({.03f, -1.52f}) && floorNear({-.40f, -1.52f}),
           "Buried terrain is removed behind the wall foot while the playable hillside remains");
    const auto shading = floorShadingNormals(mesh);
    bool unit = true, inside = true, vertical = true, smoothToe = true, raisedToe = false, hasBevel = false,
         oriented = true, frameToe = false, frameFace = false, outerFace = false, roundJoin = false;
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
                glm::lessThanEqual(glm::abs(glm::vec2(p)), level.halfSize + boardWallThickness + .00001f));
            if (t.surface == BoardSurface::West && std::abs(p.y) < 1)
            {
                frameToe |= std::abs(p.x + level.halfSize.x - MazeLayout::fillet) < .0001f &&
                            std::abs(p.z + .003f) < .0001f && n.z > .999f;
                frameFace |= std::abs(p.x + level.halfSize.x) < .0001f && n.x > .999f;
                outerFace |= std::abs(p.x + level.halfSize.x + boardWallThickness) < .0001f && n.x < -.999f;
            }
            if (std::abs(p.x) < .5f && p.y < -level.halfSize.y + .5f)
                roundJoin |= std::abs(n.x) > .25f && n.y > .25f && std::abs(n.z) < .001f;
            unit &= std::isfinite(n.z) && std::abs(glm::length(n) - 1) < .001f;
            if (t.surface == BoardSurface::InnerWall && std::abs(p.x + MazeLayout::halfWidth) < .003f &&
                p.y > 1 && p.y < 2.5f && p.z > 0 && p.z < level.wallHeight - .001f)
                vertical &= std::abs(n.z) < .001f && n.x < -.999f;
            hasBevel |= p.z > level.wallHeight - MazeLayout::crownRadius && p.z < level.wallHeight &&
                        n.z > .1f && n.z < .999f;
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
        const bool boundary = a.z == -2 * standardBallRadius && b.z == a.z;
        const bool toe = std::abs(a.z - mesh.floorHeight(a) + .003f) < .0001f &&
                         std::abs(b.z - mesh.floorHeight(b) + .003f) < .0001f;
        sealed &= count == 1 && (boundary || toe);
    }
    expect(inside && sealed, "Frame and partitions share edges all the way from the toe to the crown");
    expect(frameToe && frameFace && outerFace && boardWallThickness > 2 * MazeLayout::halfWidth,
           "The thicker frame extends outwards and curves into the floor at the original inner face");
    expect(roundJoin, "The upright frame normal turns continuously into the partition");
    expect(unit && hasBevel && vertical,
           "Rounded shoulders use unit lighting normals and leave the vertical face flat");
    expect(raisedToe && smoothToe,
           "The wall toe follows a start hill at zero background relief and matches its shading");
    expect(oriented, "Caps, junctions and rounded profile faces point outwards");

    // Roll against the south face into its T junction. Check both limits of the menu slider.
    for (const float radius : {.15f, .60f})
    {
        level.ball.radius = radius;
        BallState ball;
        ball.position = {-3, -level.halfSize.y + radius, radius};
        ball.velocity = {4, 0, 0};
        ball.angularVelocity = {0, 4 / radius, 0};
        float nearest = ball.position.x;
        bool supported = true, rebounded = false;
        for (int tick = 0; tick < 120; ++tick)
        {
            const auto contacts =
                advanceBall(mesh, level, ball, {0, -1, -9.81f}, BoardSimulation::stepSeconds);
            nearest = std::max(nearest, ball.position.x);
            if (contacts.impactImpulse > 0)
            {
                // Spin can lift the ball on rebound. The upright face must turn it back.
                rebounded = ball.velocity.x < 0 && ball.velocity.z < std::abs(ball.velocity.x);
                break;
            }
            supported &= std::abs(ball.position.z - radius) < .001f &&
                         ball.position.y >= -level.halfSize.y + radius - .001f;
        }
        expect(supported && rebounded && nearest > -MazeLayout::halfWidth - radius - .15f &&
                   nearest <= -MazeLayout::halfWidth - radius + .001f,
               "Both ball sizes reach the joint without snagging, hopping or crossing either wall");
    }
}

void checkFloorEdges(const vt::LevelDefinition& stitched)
{
    const vt::BoardMesh stitchedMesh(stitched);
    using FloorEdge = std::pair<std::uint32_t, std::uint32_t>;
    std::map<FloorEdge, int> floorUses;
    std::set<FloorEdge> shaftEdges;
    for (const auto& tri : stitchedMesh.triangles())
    {
        for (int i = 0; i < 3; ++i)
        {
            const FloorEdge edge = std::minmax(tri.vertices[i], tri.vertices[(i + 1) % 3]);
            if (tri.surface == vt::BoardSurface::Floor)
                ++floorUses[edge];
            else if (tri.surface == vt::BoardSurface::Hole)
                shaftEdges.insert(edge);
        }
    }
    bool watertight = true;
    for (const auto& [edge, uses] : floorUses)
    {
        const auto a = stitchedMesh.vertices()[edge.first], b = stitchedMesh.vertices()[edge.second];
        const bool outer = (a.x == b.x && std::abs(a.x) == stitched.halfSize.x) ||
                           (a.y == b.y && std::abs(a.y) == stitched.halfSize.y);
        watertight &= uses == (outer || shaftEdges.contains(edge) ? 1 : 2);
    }
    expect(watertight, "Local floor cuts meet the original grid and the pit rim without T-junctions");
}

void floorPatchChecks()
{
    vt::LevelDefinition stitched;
    stitched.terrain = {1, 8};
    stitched.holes = {{{-2, -1.1f}, .85f}, {{-.6f, .12f}, .83f}, {{2.1f, 2}, .76f}};
    checkFloorEdges(stitched);
    // A lip vertex lies on the diagonal of a flat cell. A second opening
    // passes just beside a corner, crossing the diagonal and both grid lines.
    stitched.terrain = {};
    stitched.holes = {{{.1f, -.4f}, .5f}, {{-1.7207413f, -1.6956482f}, .870012f}};
    checkFloorEdges(stitched);
    stitched.terrain = {2, vt::TerrainSettings::minScale};
    stitched.holes = {{{-.3f, .1f}, .5f}};
    checkFloorEdges(stitched);
}
} // namespace

int main()
{
    // Exercise a junction and a rounded free end on the actual shared wall mesh.
    vt::LevelDefinition practice;
    auto maze = std::make_shared<vt::MazeLayout>();
    maze->axes = {{{0, -3}, {0, 3}}, {{0, 0}, {2, 0}}};
    practice.maze = maze;
    vt::BoardMesh barrier(practice);
    expect(!barrier.wallOutline().empty(), "Inner walls expose a closed footprint");
    vt::BallState kicked;
    kicked.position = {-1, 1, practice.ball.radius};
    kicked.velocity = {9, 0, 0};
    float furthest = kicked.position.x;
    for (int i = 0; i < 45; ++i)
    {
        vt::advanceBall(barrier, practice, kicked, {0, 0, -9.81f}, vt::BoardSimulation::stepSeconds);
        furthest = std::max(furthest, kicked.position.x);
    }
    expect(furthest < -.48f, "A fast ball rebounds from the inner wall");
    for (const auto& tri : barrier.triangles())
        if (tri.surface == vt::BoardSurface::WallTop)
            expect(tri.normal.z > .999f, "Wall crowns share a level top");
    wallProfileChecks();
    floorPatchChecks();
    checkpointTimingChecks();
    boardAccelerationChecks();
    meshChecks();
    cupEntryChecks();
    cupSeamChecks();
    boardVisualChecks();
    localReliefChecks();
    altarChecks();
    terrainChecks();
    grassTrailChecks();
    floorPatternChecks();
    gardenChecks();
    contactChecks();
    physicsSettingsChecks();
    vt::LevelDefinition level;
    vt::BoardSimulation board(level);
    steps(board, 120);
    expect(glm::vec2(board.frame().ball.position) == level.start &&
               glm::length(board.frame().ball.velocity) == 0,
           "A level board must keep a resting ball at its spawn");
    expect(!board.frame().runStartTick && board.frame().runTicks() == 0 && board.frame().losses == 0,
           "Waiting on the start leaves the run clock and losses at zero");

    std::optional<std::uint64_t> departure;
    for (int i = 0; i < 84; ++i)
    {
        board.step({1, 0}, 25);
        if (!departure &&
            glm::distance(glm::vec2(board.frame().ball.position), level.start) > level.startRadius)
            departure = board.frame().tick;
        expect(board.frame().runStartTick == departure, "Clock starts exactly at the first exit");
    }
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
    for (int i = 0; i < 180 && !departure; ++i)
    {
        board.step({1, 0}, 25);
        if (glm::distance(glm::vec2(board.frame().ball.position), level.start) > level.startRadius)
            departure = board.frame().tick;
        expect(board.frame().runStartTick == departure, "Clock starts exactly at the first exit");
    }
    expect(departure.has_value(), "A rolling ball leaves the start and starts the clock");
    const auto elapsedBefore = board.frame().runTicks();
    steps(board, 12);
    expect(board.frame().runStartTick == departure && board.frame().runTicks() == elapsedBefore + 12,
           "The clock advances one tenth in twelve simulation steps");
    board.reset(level);
    steps(board, 36, {1, 0});
    const auto onStart = board.frame().ball;
    steps(board, 1);
    expect(onStart.position.x < level.start.x + level.startRadius &&
               board.frame().ball.velocity.x < onStart.velocity.x,
           "A flat start marker exerts no outward force after the board is leveled");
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

    level.goalDepth = .6f * vt::standardBallRadius;
    level.start = level.goal + glm::vec2(-.58f, 0);
    board.reset(level);
    steps(board, 1);
    expect(board.frame().ball.velocity.x > 0, "A slow ball rolls down the bowl toward its center");
    constexpr unsigned goalDurationTicks = 4 * vt::BoardSimulation::ticksPerSecond / 10;
    unsigned settled = 0;
    for (int tick = 0; tick < 900 && board.frame().goal != vt::GoalState::Complete; ++tick)
    {
        board.step({}, 0);
        const auto& frame = board.frame();
        settled = frame.goalHold > 0 ? settled + 1 : 0;
        expect(std::abs(frame.goalHold - float(settled) / goalDurationTicks) < 1e-6f,
               "The finish ring must advance uniformly over 0.4 seconds of uninterrupted settling");
    }
    expect(settled == goalDurationTicks && board.frame().goal == vt::GoalState::Complete &&
               board.frame().goalHold == 1,
           "The goal must catch a slow ball after the full settling time");
    const auto completeTick = board.frame().tick;
    const auto completeRunTicks = board.frame().runTicks();
    steps(board, 100, {-1, 0});
    expect(board.frame().tick == completeTick, "A completed board must stay settled");
    expect(board.frame().runTicks() == completeRunTicks, "Victory freezes the run clock");
    expect(board.frame().tiltRadians.x < 0, "A completed board must keep following the tilt command");

    level.start = {-3.5f, 0};
    level.goal = {1, 0};
    board.reset(level);
    bool entered = false;
    bool passedThrough = false;
    for (int i = 0; i < 330; ++i)
    {
        board.step({1, 0}, 55);
        entered |= glm::distance(glm::vec2(board.frame().ball.position), level.goal) < level.goalRadius;
        passedThrough |= entered && board.frame().goal == vt::GoalState::Outside &&
                         board.frame().ball.position.x > level.goal.x + level.goalRadius;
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
    expect(board.frame().runStartTick && board.frame().runTicks() > 0,
           "A completed normal run retains its elapsed time");
    const auto finishedRunTicks = board.frame().runTicks();
    steps(board, 120);
    expect(board.frame().runTicks() == finishedRunTicks, "A completed normal run keeps its result");

    auto largeLevel = vt::makePrototypeLevel();
    largeLevel.start.y += .25f; // Approach the rim on a line that misses the center of the hole.
    vt::BoardSimulation prototype(largeLevel);
    expect(largeLevel.halfSize == glm::vec2(8, 10), "The playable prototype uses the expanded board");
    const auto firstHole = largeLevel.holes.front();
    bool rolledOverLip = false;
    for (int i = 0; i < 300 && !prototype.frame().falling; ++i)
    {
        prototype.step({1, 0}, 25);
        const auto& frame = prototype.frame();
        const float inset =
            firstHole.radius - glm::distance(glm::vec2(frame.ball.position), firstHole.center);
        rolledOverLip |= inset > .06f && !frame.falling && frame.ball.position.z < largeLevel.ball.radius;
    }
    const auto entry = prototype.frame().ball;
    const auto deathRunTicks = prototype.frame().runTicks();
    const auto firstDeparture = prototype.frame().runStartTick;
    expect(prototype.frame().losses == 1 && prototype.frame().respawns == 0 && firstDeparture,
           "Count the first loss immediately at lava contact");
    expect(rolledOverLip && prototype.frame().falling && entry.position.z < -largeLevel.ball.radius &&
               entry.velocity.z < 0,
           "Loss is confirmed only below the mouth after a continuous descent over the rim");
    expect(prototype.frame().lavaFlash > .9f && entry.position.z - largeLevel.ball.radius <= vt::lavaHeight &&
               glm::distance(glm::vec2(prototype.frame().fallOrigin), firstHole.center) < firstHole.radius &&
               std::abs(prototype.frame().fallOrigin.z - largeLevel.ball.radius - vt::lavaHeight) < .0001f,
           "Only a hit on the lava surface triggers the localized loss flash");
    steps(prototype, 8);
    expect(prototype.frame().falling && prototype.frame().ball.position.z < entry.position.z,
           "A confirmed loss continues along the simulated trajectory");
    steps(prototype, 22);
    expect(std::abs(prototype.frame().lavaFlash - .5f) < .0001f,
           "The impact is still active after 0.25 seconds");
    steps(prototype, 30);
    expect(prototype.frame().lavaFlash == 0.f && prototype.frame().falling,
           "The flash and heat pulse end before the camera leaves the pit");
    int waiting = 60;
    while (!prototype.frame().respawns && waiting < 145)
    {
        prototype.step({}, 25);
        ++waiting;
    }
    expect(waiting == 72, "The respawn timer starts at lava contact and lasts exactly 0.6 seconds");
    const auto marks = prototype.frame().grassTrail.samples();
    expect(marks.size() > 1 && marks.back().start && marks.back().point == largeLevel.start,
           "Surviving prints must not connect the pit to the respawn point");
    expect(!prototype.frame().falling && prototype.frame().lavaFlash == 0.f &&
               prototype.frame().respawns == 1 &&
               prototype.frame().ball.position ==
                   glm::vec3(largeLevel.start,
                             prototype.mesh()->floorHeight(largeLevel.start) + largeLevel.ball.radius) &&
               glm::length(prototype.frame().ball.velocity) == 0 &&
               glm::length(prototype.frame().ball.angularVelocity) == 0,
           "The same layout respawns a stationary ball at its start");
    expect(prototype.frame().runStartTick == firstDeparture &&
               prototype.frame().runTicks() == deathRunTicks + 72 && prototype.frame().losses == 1,
           "Death animation and respawn continue the original clock and count one loss");
    steps(prototype, 120);
    expect(prototype.frame().runTicks() == deathRunTicks + 192 && prototype.frame().losses == 1,
           "Waiting back on the start cannot stop or reset the clock");

    vt::LevelDefinition checkpointLevel;
    checkpointLevel.start = {-2.3f, 0};
    checkpointLevel.checkpoints[0] = {{0, 0}, .16f};
    board.reset(checkpointLevel);
    bool chargedOnPass = false;
    for (int i = 0; i < 260 && board.frame().ball.position.x < 1.f; ++i)
    {
        board.step({1, 0}, 25);
        chargedOnPass |= board.frame().checkpointHold > 0;
    }
    expect(chargedOnPass && !board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0 && board.frame().visitedCheckpointCount() == 0 &&
               board.level().checkpointCount() == 1,
           "Leaving a checkpoint before the hold completes clears its progress");
    for (int i = 0; i < 480 && !board.frame().chargingCheckpoint; ++i)
        board.step({-1, 0}, 25);
    expect(board.frame().chargingCheckpoint == 0 && !board.frame().activeCheckpoint &&
               std::abs(board.frame().checkpointHold - 1.f / captureDurationTicks) < 1e-6f,
           "Returning after a fast pass starts with exactly one tick of progress");

    checkpointLevel.start = {-2.6f, 0};
    checkpointLevel.checkpoints[0] = {{-1.45f, 0}, .63f};
    checkpointLevel.checkpoints[1] = {{.05f, 0}, .84f};
    checkpointLevel.holes.push_back({{1.95f, 0}, .85f});
    board.reset(checkpointLevel);
    bool showedProgress = false;
    bool firstActive = false;
    for (int i = 0; i < 640 && !board.frame().falling; ++i)
    {
        board.step({1, 0}, 16);
        const auto& frame = board.frame();
        showedProgress |= frame.chargingCheckpoint == 0 && frame.checkpointHold > 0 &&
                          frame.checkpointHold < 1 && !frame.activeCheckpoint;
        firstActive |=
            frame.activeCheckpoint == 0 && frame.visitedCheckpointCount() == 1 && frame.visitedCheckpoints[0];
    }
    expect(showedProgress && firstActive && board.frame().activeCheckpoint == 1 && board.frame().falling,
           "Checkpoint progress leads to activation and a later checkpoint replaces the first one");
    expect(board.frame().visitedCheckpointCount() == 2 && board.level().checkpointCount() == 2,
           "Switching checkpoints remembers both captured points and counts only distinct visits");
    const auto checkpointDeathTicks = board.frame().runTicks();
    expect(board.frame().losses == 1 && board.frame().respawns == 0,
           "A death after a checkpoint counts immediately too");
    for (int i = 0; i < 145 && !board.frame().respawns; ++i)
        board.step({}, 25);
    expect(board.frame().respawns == 1 && board.frame().activeCheckpoint == 1 &&
               board.frame().ball.position ==
                   glm::vec3(checkpointLevel.checkpoints[1].center, checkpointLevel.ball.radius),
           "After the fall, the ball respawns at the most recently activated checkpoint");
    expect(board.frame().losses == 1 && board.frame().runTicks() == checkpointDeathTicks + 72,
           "Checkpoint respawn preserves the clock and accumulated losses");
    expect(board.frame().visitedCheckpointCount() == 2,
           "Checkpoint respawn preserves the visited checkpoints");
    bool reactivationProgress = false;
    for (int i = 0; i < 480 && board.frame().activeCheckpoint != 0; ++i)
    {
        board.step({-1, 0}, 16);
        const auto& frame = board.frame();
        reactivationProgress |= frame.chargingCheckpoint == 0 && frame.checkpointHold > 0 &&
                                frame.checkpointHold < 1 && frame.activeCheckpoint == 1 &&
                                frame.visitedCheckpointCount() == 2;
    }
    expect(reactivationProgress && board.frame().activeCheckpoint == 0 &&
               board.frame().visitedCheckpointCount() == 2,
           "Reactivating a previously visited checkpoint changes the spawn without counting it twice");
    board.reset(checkpointLevel);
    expect(!board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0 && board.frame().visitedCheckpointCount() == 0,
           "A new run clears checkpoint selection and progress");
    expect(!board.frame().runStartTick && board.frame().runTicks() == 0 && board.frame().losses == 0,
           "Restart clears both run counters");

    // A ball that reaches the hole bevel before the board levels must roll into the hole, not hover.
    vt::LevelDefinition lipLevel;
    lipLevel.start = {-1.0f, 0};
    lipLevel.holes.push_back({{1.5f, 0}, 0.90f});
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

    // Throw the ball over the frame, then let it fall beside the board.
    board.reset(vt::LevelDefinition{});
    const auto homeBall = board.frame().ball.position;
    for (int i = 0; i < 90; ++i)
        board.step({}, 0, {-30, 0, -30}, i == 0 ? board.hopSpeed() : 0.f);
    expect(board.frame().ball.position.x > board.level().halfSize.x + vt::boardWallThickness &&
               board.frame().losses == 0,
           "The test throw must clear the outer frame");
    for (int i = 0; i < 2000 && !board.frame().respawns; ++i)
        board.step({}, 0);
    expect(board.frame().losses == 1 && board.frame().respawns == 1 && !board.frame().falling &&
               glm::distance(board.frame().ball.position, homeBall) < .01f,
           "A ball that leaves the board is lost once and respawns");

    for (std::uint32_t seed = 0; seed < 1000; ++seed)
    {
        const auto layout = vt::makeRandomLevel(seed);
        expect(layout.maze && layout.halfSize == glm::vec2(16, 20) && layout.holes.size() >= 12 &&
                   layout.holes.size() <= 16,
               "Each seed includes a full maze and its hazards");
        for (const auto& passage : layout.maze->passages)
            for (const auto& hole : layout.holes)
                expect(vt::distanceTo(hole.center, passage) > hole.radius + .60f,
                       "A maximum-radius ball can cross each selected portal without jumping a pit");
        const auto edge = layout.halfSize - layout.goalRadius;
        for (const auto& site : layout.altars())
        {
            const float clearance = site.outerRadius() + vt::MazeLayout::fillet;
            expect(glm::all(glm::lessThanEqual(glm::abs(site.center) + clearance, layout.halfSize)),
                   "All four altar arrows must fit inside the frame");
            for (const auto& axis : layout.maze->axes)
                expect(vt::distanceTo(site.center, axis) >= clearance + vt::MazeLayout::halfWidth,
                       "An altar arrow must clear wall bases");
            for (const auto& hole : layout.holes)
                expect(glm::distance(site.center, hole.center) >= site.outerRadius() + hole.radius,
                       "Altar arrows must stay clear of pit rims");
        }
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

    // The game draws any 32-bit seed. Spread the sample over that range and name each failure.
    for (std::uint32_t i = 0; i < 128; ++i)
    {
        const std::uint32_t seed = i * 2654435769u;
        try
        {
            const vt::BoardMesh mesh(vt::makeRandomLevel(seed));
            expect(!mesh.triangles().empty(), "A generated layout must produce a mesh");
        }
        catch (const std::exception& error)
        {
            std::fprintf(stderr, "Layout seed %u: %s\n", static_cast<unsigned>(seed), error.what());
            expect(false, "Every sampled seed must produce a mesh");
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
    const auto wallAt = [](auto& level, glm::vec2 p)
    {
        auto maze = std::make_shared<vt::MazeLayout>();
        maze->axes.push_back({p, p + glm::vec2(.25f, 0)});
        level.maze = maze;
    };
    expect(rejects([&](auto& l) { wallAt(l, {std::nanf(""), 0}); }),
           "Non-finite wall coordinates are rejected");
    expect(rejects([&](auto& l) { wallAt(l, l.start); }), "The start must clear the wall foot");
    expect(rejects([&](auto& l) { wallAt(l, l.goal); }), "The finish must clear the wall foot");
    expect(rejects(
               [&](auto& l)
               {
                   l.checkpoints[0] = {{1, -2}, .5f};
                   wallAt(l, {1, -2});
               }),
           "An active checkpoint must clear the wall foot");
    expect(rejects(
               [&](auto& l)
               {
                   l.holes = {{{0, 1}, .8f}};
                   wallAt(l, {0, 1});
               }),
           "The mouth of a shaft must clear the wall foot");
    auto narrowThroat = vt::LevelDefinition{};
    narrowThroat.holes.push_back({{0, 0}, .60f});
    board.reset(narrowThroat);
    steps(board, 3);
    const auto savedMesh = board.mesh();
    const auto savedTick = board.frame().tick;
    auto tooLarge = narrowThroat.physicsSettings();
    tooLarge.ball.radius = .55f;
    bool applyRejected = false;
    try
    {
        board.restartWithPhysics(tooLarge);
    }
    catch (const std::invalid_argument&)
    {
        applyRejected = true;
    }
    expect(applyRejected && board.mesh() == savedMesh && board.frame().tick == savedTick &&
               board.level().ball.radius == narrowThroat.ball.radius,
           "Applying an oversized sphere preserves the current level and run");
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .60f});
                   l.ball.radius = .55f;
               }),
           "A sphere larger than the throat must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .60f});
                   l.ball.radius = .5038f;
               }),
           "The sphere must clear the inscribed faces of the throat");

    expect(rejects([](auto& l) { l.terrain.scale = 0; }), "Zero terrain wavelength is invalid");
    expect(rejects([](auto& l) { l.terrain.relief = 2.1f; }), "Out-of-range relief is rejected");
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
    expect(rejects([](auto& l) { l.holes.push_back({{0, 0}, -1}); }),
           "Negative hole radius must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .6f});
                   l.holes.push_back({{.5f, 0}, .6f});
               }),
           "Overlapping openings must be rejected");
    expect(rejects([](auto& l) { l.holes.push_back({l.start, .5f}); }), "A hole cannot contain the spawn");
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

    // 1D.2: distinct, repeatable 12-rune Elder Futhark phrases per altar site,
    // using all 24 glyphs across layouts and preserved across restarts and physics edits.
    {
        std::array<bool, vt::elderFutharkCount> seenGlyphs{};
        for (std::uint32_t seed : {0u, 1u, 42u, 913u, 2026u, 0xDEADBEEFu})
        {
            const auto first = vt::altarRunePhrases(seed);
            const auto repeat = vt::altarRunePhrases(seed);
            expect(first == repeat, "Altar rune phrases must be deterministic for a layout seed");
            for (std::size_t site = 0; site < first.size(); ++site)
            {
                std::array<bool, vt::elderFutharkCount> used{};
                for (std::uint8_t glyph : first[site])
                {
                    expect(glyph < vt::elderFutharkCount && !used[glyph],
                           "Each altar phrase must choose 12 distinct glyphs from the 24-glyph set");
                    used[glyph] = true;
                    seenGlyphs[glyph] = true;
                }
                for (std::size_t other = site + 1; other < first.size(); ++other)
                    expect(first[site] != first[other],
                           "Each altar site on a board must have a distinct rune phrase");
            }
        }
        expect(std::all_of(seenGlyphs.begin(), seenGlyphs.end(), [](bool v) { return v; }),
               "Phrase selection must draw from the full 24-glyph Elder Futhark set");
        const auto proto = vt::altarRunePhrases(std::nullopt);
        expect(proto[2] != proto[3], "Both checkpoints on a prototype level must carry different phrases");
        vt::BoardSimulation runeSim(vt::makeRandomLevel(913));
        const auto initialPhrases = vt::altarRunePhrases(runeSim.level().floorPatternSeed);
        auto modified = runeSim.level().physicsSettings();
        modified.terrain.relief = 1.2f;
        runeSim.restartWithPhysics(modified);
        expect(vt::altarRunePhrases(runeSim.level().floorPatternSeed) == initialPhrases,
               "Altar rune phrases must survive restarts and physics changes");
    }

    std::printf("Board checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

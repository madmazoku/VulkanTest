#include "play/simulation.h"
#include "view/visibility.h"
#include "view_checks.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/constants.hpp>
#include <limits>

namespace vt::checks
{
namespace
{
// Independent reference: solve ray/segment intersections one at a time, including
// both endpoints. No angular ordering or assumptions about which wall is closest.
double hit(glm::dvec2 eye, glm::dvec2 ray, glm::dvec2 a, glm::dvec2 b)
{
    const auto d = b - a;
    const auto q = a - eye;
    const double det = ray.y * d.x - ray.x * d.y;
    if (det != 0)
    {
        const double t = (q.y * d.x - q.x * d.y) / det;
        const double u = (ray.x * q.y - ray.y * q.x) / det;
        if (t >= 0 && u >= 0 && u <= 1)
            return t;
    }
    return std::numeric_limits<double>::infinity();
}

double range(VisibilityFrame frame, glm::dvec2 ray)
{
    double nearest = std::numeric_limits<double>::infinity();
    if (frame.polygon.empty())
        return nearest;
    auto previous = frame.polygon.back();
    for (const auto p : frame.polygon)
    {
        nearest = std::min(nearest, hit(frame.origin, ray, previous, p));
        previous = p;
    }
    return nearest;
}

void compare(glm::vec2 h, std::span<const MazeSegment> walls, VisibilityFrame frame, int rays)
{
    const auto p = frame.origin;
    expect(frame.polygon.size() >= 3, "A valid position must have a polygon");
    for (std::size_t i = 0; i < frame.polygon.size(); ++i)
    {
        const auto a = frame.polygon[i], b = frame.polygon[(i + 1) % frame.polygon.size()];
        expect(a != b && glm::all(glm::lessThanEqual(glm::abs(a), h)),
               "Distinct finite vertices inside arena");
        const auto x = a - p, y = b - p;
        expect(x.x * y.y - x.y * y.x >= -1.e-4f, "Counter-clockwise fan");
    }
    for (int i = 0; i < rays; ++i)
    {
        const double angle = (i + .317) * glm::two_pi<double>() / rays;
        const glm::dvec2 ray(std::cos(angle), std::sin(angle));
        const glm::dvec2 corner = glm::sign(ray) * glm::dvec2(h);
        const auto side = (corner - glm::dvec2(p)) / ray;
        double expected = std::min(side.x, side.y);
        for (const auto& wall : walls)
            expected = std::min(expected, hit(p, ray, wall.a, wall.b));
        const double actual = range(frame, ray);
        if (!(std::abs(expected - actual) < .0005))
        {
            std::fprintf(stderr, "Ray at (%.3f, %.3f), angle %.9f: expected %.6f, got %.6f\n", p.x, p.y,
                         angle, expected, actual);
            expect(false, "Visibility boundary agrees with exhaustive intersections");
            return;
        }
    }
}

void compare(const BoardMesh& mesh, VisibilityFrame frame, int rays)
{
    compare(mesh.halfSize(), mesh.wallOutline(), frame, rays);
}

// Replay the renderer's L-shaped wall in both orientations. The short
// arm hides part of the long one as the observer passes its rounded tip.
void movingCorner(float sign)
{
    LevelDefinition level;
    level.layout.halfSize = {8, 10};
    auto maze = std::make_shared<MazeLayout>();
    const glm::vec2 corner{-1.5f * sign, 1.2f};
    maze->axes = {{{corner.x, -.1f}, corner}, {corner, {3.5f * sign, corner.y}}};
    level.layout.maze = maze;
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    float previous = 0;
    for (int i = 0; i <= 96; ++i)
    {
        const auto frame = visibility.update({-2.65f * sign, -.65f - .01f * i});
        // Find the leftmost visible point (rightmost in the mirror) on the long face.
        const float face = corner.y - MazeLayout::halfWidth;
        float x = level.layout.halfSize.x;
        for (const auto point : frame.polygon)
            if (std::abs(point.y - face) < .005f && point.x * sign > corner.x * sign + MazeLayout::halfWidth)
                x = std::min(x, point.x * sign);
        if (x > 3.5f)
        {
            expect(false, "A sight cut must reach the long arm");
            return;
        }
        expect(i == 0 || (previous > x && previous - x < .12f), "The far cut should move continuously");
        previous = x;
        const glm::vec2 hidden{sign * (x - .04f), face - .002f};
        const glm::vec2 visible{sign * (x + .04f), face - .002f};
        expect(range(frame, hidden - frame.origin) < 1 && range(frame, visible - frame.origin) > 1,
               "The two sides of the moving cut must stay on opposite sides of the shadow");
    }
}

// The renderer check uses these camera stops on seed 913. Keep the GPU
// review scene meaningful if the layout generator or passage widths change.
void checkPreview(const LevelDefinition& level, VisibilitySystem& visibility)
{
    const auto& beacon = objectsOf<CheckpointAltar>(level.layout.objects).at(1)->seat();
    const auto glass = visibility.update({-13, 6});
    const auto toward = beacon.center - glass.origin;
    expect(range(glass, toward) < 1 && range(glass, toward - glm::vec2(0, beacon.radius)) > 1,
           "The sight boundary should cross the checkpoint below its beacon");

    const auto pit =
        std::find_if(level.layout.holes.begin(), level.layout.holes.end(), [](const BoardHole& hole)
                     { return hole.center.x < -12 && std::abs(hole.center.y - 2) < 1; });
    if (pit == level.layout.holes.end())
    {
        expect(false, "Renderer check requires a shaft near the west wall");
        return;
    }
    const auto top = pit->center + glm::vec2(0, .5f * pit->radius);
    const auto bottom = pit->center - glm::vec2(0, .5f * pit->radius);
    const auto partial = visibility.update({-9, 1.55f});
    expect(std::any_of(
               partial.polygon.begin(), partial.polygon.end(), [&](glm::vec2 v)
               { return v.x == -level.layout.halfSize.x && std::abs(v.y - pit->center.y) < pit->radius; }),
           "The visible west border must end at the same sight cut as the floor beside the shaft");
    expect(range(partial, top - partial.origin) > 1 && range(partial, bottom - partial.origin) < 1,
           "Only the upper half of the shaft should be in sight");
    const auto hidden = visibility.update({-9, .45f});
    expect(range(hidden, top - hidden.origin) < 1, "Moving south hides the shaft");
}
} // namespace

void fogTimingChecks()
{
    FogClock fog;
    const auto initial = fog;
    fog.advance(3600, 0);
    expectEqual(fog.stepsSince(initial), 0, "Zero forgetting preserves the explored map");
    fog.advance(0, 1);
    expectEqual(fog.stepsSince(initial), 0, "Paused time does not age the map");
    // With the default three-second half-life, progress starts well before the third second.
    FogClock normal;
    for (unsigned tick = 1; tick <= 360; ++tick)
    {
        normal.advance(BoardSimulation::stepSeconds, 1.f / 3);
        expectEqual(normal.stepsSince(initial), tick * FogClock::stepsPerHalfLife / 360,
                    "Forgetting advances throughout the half-life");
    }
    for (int fps : {30, 60, 120, 240})
    {
        FogClock slow;
        FogClock last;
        unsigned total = 0;
        for (int i = 0; i < fps * 120; ++i)
        {
            slow.advance(1. / fps, 1.f / 120);
            total += slow.stepsSince(last);
            last = slow;
        }
        expect(total == FogClock::stepsPerHalfLife && slow.stepsSince(initial) == total,
               "Slow rates retain fractions and skipped frames at every FPS");
    }
    fog.advance(.25, 2);
    fog.advance(200, 0);
    fog.advance(1, .5f);
    expectEqual(fog.stepsSince(initial), FogClock::stepsPerHalfLife,
                "Changing speed only affects future game time");
    const auto recent = fog;
    fog.advance(1000, 1);
    expectEqual(fog.stepsSince(recent), FogClock::expired, "Old data expires without wrapping");
    fog.advance(0, std::numeric_limits<float>::infinity());
    expect(fog.instant() && fog.stepsSince(fog) == FogClock::expired, "Instant needs no elapsed time");
    fog.advance(0, 0);
    const auto beforeRestart = fog;
    fog.restart();
    expect(fog.stepsSince(beforeRestart) == FogClock::expired && fog.stepsSince(fog) == 0,
           "Replay clears history even at the same position");
    const BoardMesh mesh(makePrototypeLevel());
    VisibilitySystem view(mesh);
    const auto stationary = view.update({1, 0}, fog);
    fog.advance(1, 1);
    const auto after = view.update({1, 0}, fog);
    expect(after.polygon.data() == stationary.polygon.data() &&
               after.clock.stepsSince(stationary.clock) == FogClock::stepsPerHalfLife,
           "A cached polygon must still forward the updated clock");
}

void invalidFogTimingChecks()
{
    constexpr float inf = std::numeric_limits<float>::infinity();
    constexpr float nan = std::numeric_limits<float>::quiet_NaN();
    FogClock fog;
    fog.advance(8, 1);
    const auto last = fog;
    fog.advance(-5, 1);
    fog.advance(nan, 1);
    fog.advance(inf, 1);
    fog.advance(1, nan);
    fog.advance(1, -1);
    fog.advance(1, -inf);
    expect(!fog.instant() && fog.stepsSince(last) == 0, "Invalid timing leaves the clock unchanged");
    fog.advance(1, 1);
    expectEqual(fog.stepsSince(last), FogClock::stepsPerHalfLife, "Valid time resumes after invalid input");
    fog.advance(0, inf);
    fog.advance(-1, 0);
    expect(fog.instant(), "Invalid input cannot disable instant forgetting");
    fog.advance(std::numeric_limits<double>::max(), 2);
    const auto expired = fog;
    fog.advance(1, 1);
    expect(expired.stepsSince(last) == FogClock::expired &&
               fog.stepsSince(expired) == FogClock::stepsPerHalfLife,
           "An extreme time jump expires the mask without breaking subsequent frames");
}

void westwardRayChecks()
{
    const glm::vec2 halfSize{4, 5};
    const MazeSegment walls[] = {
        {{-1, +0.f}, {-1, 1}}, {{-1, 1}, {-2, 1}}, {{-2, 1}, {-2, -0.f}}, {{-2, -0.f}, {-1, +0.f}}};
    // Use independent instances so signed zeros cannot hit the stationary view cache.
    VisibilitySystem positive(halfSize, walls), negative(halfSize, walls);
    const auto a = positive.update({0, +0.f});
    const auto b = negative.update({0, -0.f});
    expect(a.polygon.size() == 8 &&
               std::equal(a.polygon.begin(), a.polygon.end(), b.polygon.begin(), b.polygon.end()),
           "Signed zeros on a westward wall edge produce a single angular event");
    compare(halfSize, walls, a, 1024);
    compare(halfSize, walls, b, 1024);
}

void openBoardChecks()
{
    const BoardMesh mesh(makePrototypeLevel());
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({0, 0});
    const auto half = mesh.halfSize();
    expectNear({{range(frame, {1, 0}), half.x, .0001}, {range(frame, {0, 1}), half.y, .0001}},
               "Pits, start hill, checkpoints and goal do not block the view");
    const double diagonal = range(frame, glm::normalize(glm::dvec2(half)));
    expect(diagonal < glm::length(half) && diagonal > glm::length(half) - MazeLayout::fillet,
           "The rounded inner corner blocks only the end of a diagonal sightline");
    compare(mesh, frame, 128);
    const auto* cached = frame.polygon.data();
    expect(visibility.update({0, 0}).polygon.data() == cached, "Reuse the stationary view");
    compare(mesh, visibility.update({7.9f, -9.9f}), 256);
    expect(visibility.update(mesh.halfSize()).polygon.empty(), "Invalid origin discards the old result");
    expect(visibility.update({NAN, 0}).polygon.empty(), "Non-finite origin cannot enter the sweep");
    compare(mesh, visibility.update({1, 0}), 128);
}

void wallJunctionChecks()
{
    LevelDefinition level;
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{0, -7}, {0, 2}}, {{0, 0}, {2, 0}}};
    level.layout.maze = maze;
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({-2, 1});
    expectNear({{range(frame, {1, 0}), (2 - MazeLayout::halfWidth), .005}},
               "Stop at the near wall face, not at its centerline");
    expect(range(frame, {1, 1.5}) > 2.5, "View opens beyond the rounded end");
    compare(mesh, frame, 2048);
    expect(visibility.update(mesh.wallOutline().front().a).polygon.empty(),
           "No invalid rays at a wall vertex");
    for (glm::vec2 p : {glm::vec2(1, 1), glm::vec2(1, -1), glm::vec2(3, 0), glm::vec2(-.4f, -4.6f)})
        compare(mesh, visibility.update(p), 1024);
}

void movingCornerChecks()
{
    movingCorner(1);
    movingCorner(-1);
}

void narrowOpeningChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {16, 20};
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-18, 12}, {-.27f, 12}}, {{.27f, 12}, {18, 12}}};
    level.layout.maze = maze;
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({0, -19});
    expectNear({{range(frame, {0, 1}), 39, .001}}, "No range limit through a distant slit");
    expect(range(frame, {.01, 1}) < 31, "The wall next to the slit still blocks sight");
    compare(mesh, frame, 2048);
}

void generatedMazeChecks()
{
    const auto level = makeRandomLevel(913);
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    checkPreview(level, visibility);
    for (const auto origin : {glm::vec2(11.15f, -14.32f), glm::vec2(14.1f, -14.35f), glm::vec2(13, -15),
                              glm::vec2(-6.46f, -13.67f), glm::vec2(12.36f, -13.3f)})
        compare(mesh, visibility.update(origin), 512);
    const glm::vec2 home = startPlace(level.layout).center;
    const auto start = visibility.update(home);
    const std::vector<glm::vec2> expected(start.polygon.begin(), start.polygon.end());
    for (const auto& object : level.layout.objects)
        compare(mesh, visibility.update(object->seat().center), 256);
    for (std::size_t i = 0; i < level.layout.maze->passages.size(); i += 23)
    {
        const auto& path = level.layout.maze->passages[i];
        compare(mesh, visibility.update((path.a + path.b) * .5f), 128);
    }
    const auto again = visibility.update(home);
    expect(std::equal(expected.begin(), expected.end(), again.polygon.begin(), again.polygon.end()),
           "Returning to the same position restores the same polygon");
}
} // namespace vt::checks

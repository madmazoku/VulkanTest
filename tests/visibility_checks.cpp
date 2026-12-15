#include "board_simulation.h"
#include "visibility.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/gtc/constants.hpp>
#include <limits>

namespace
{
using namespace vt;

int failures = 0;
void check(bool ok, const char* message)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}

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

void compare(const BoardMesh& mesh, VisibilityFrame frame, int rays)
{
    const auto h = mesh.halfSize();
    const auto p = frame.origin;
    check(frame.polygon.size() >= 3, "A valid position must have a polygon");
    for (std::size_t i = 0; i < frame.polygon.size(); ++i)
    {
        const auto a = frame.polygon[i], b = frame.polygon[(i + 1) % frame.polygon.size()];
        check(a != b && glm::all(glm::lessThanEqual(glm::abs(a), h)),
              "Distinct finite vertices inside arena");
        const auto x = a - p, y = b - p;
        check(x.x * y.y - x.y * y.x >= -1.e-4f, "Counter-clockwise fan");
    }
    for (int i = 0; i < rays; ++i)
    {
        const double angle = (i + .317) * glm::two_pi<double>() / rays;
        const glm::dvec2 ray(std::cos(angle), std::sin(angle));
        const glm::dvec2 corner = glm::sign(ray) * glm::dvec2(h);
        const auto side = (corner - glm::dvec2(p)) / ray;
        double expected = std::min(side.x, side.y);
        for (const auto& wall : mesh.wallOutline())
            expected = std::min(expected, hit(p, ray, wall.a, wall.b));
        const double actual = range(frame, ray);
        if (!(std::abs(expected - actual) < .0005))
        {
            std::fprintf(stderr, "Ray at (%.3f, %.3f), angle %.9f: expected %.6f, got %.6f\n", p.x, p.y,
                         angle, expected, actual);
            check(false, "Visibility boundary agrees with exhaustive intersections");
            return;
        }
    }
}

void openBoard()
{
    const BoardMesh mesh(makePrototypeLevel());
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({0, 0});
    check(frame.polygon.size() == 4, "Pits, start hill, checkpoints and goal do not block the view");
    compare(mesh, frame, 128);
    const auto* cached = frame.polygon.data();
    check(visibility.update({0, 0}).polygon.data() == cached, "Reuse the stationary view");
    compare(mesh, visibility.update({7.9f, -9.9f}), 256);
    check(visibility.update(mesh.halfSize()).polygon.empty(), "Invalid origin discards the old result");
    check(visibility.update({NAN, 0}).polygon.empty(), "Non-finite origin cannot enter the sweep");
    compare(mesh, visibility.update({1, 0}), 128);
}

void junction()
{
    LevelDefinition level;
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{0, -7}, {0, 2}}, {{0, 0}, {2, 0}}};
    level.maze = maze;
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({-2, 1});
    check(std::abs(range(frame, {1, 0}) - (2 - MazeLayout::halfWidth)) < .005,
          "Stop at the near wall face, not at its centerline");
    check(range(frame, {1, 1.5}) > 2.5, "View opens beyond the rounded end");
    compare(mesh, frame, 2048);
    check(visibility.update(mesh.wallOutline().front().a).polygon.empty(),
          "No invalid rays at a wall vertex");
    for (glm::vec2 p : {glm::vec2(1, 1), glm::vec2(1, -1), glm::vec2(3, 0), glm::vec2(-.4f, -4.6f)})
        compare(mesh, visibility.update(p), 1024);
}

void narrowOpening()
{
    LevelDefinition level;
    level.halfSize = {16, 20};
    auto maze = std::make_shared<MazeLayout>();
    maze->axes = {{{-18, 12}, {-.27f, 12}}, {{.27f, 12}, {18, 12}}};
    level.maze = maze;
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    const auto frame = visibility.update({0, -19});
    check(std::abs(range(frame, {0, 1}) - 39) < .001, "No range limit through a distant slit");
    check(range(frame, {.01, 1}) < 31, "The wall next to the slit still blocks sight");
    compare(mesh, frame, 2048);
}

void generatedMaze()
{
    const auto level = makeRandomLevel(913);
    const BoardMesh mesh(level);
    VisibilitySystem visibility(mesh);
    const auto start = visibility.update(level.start);
    const std::vector<glm::vec2> expected(start.polygon.begin(), start.polygon.end());
    for (auto p : {level.start, level.goal, level.checkpoints[0].center, level.checkpoints[1].center})
        compare(mesh, visibility.update(p), 256);
    for (std::size_t i = 0; i < level.maze->passages.size(); i += 23)
    {
        const auto& path = level.maze->passages[i];
        compare(mesh, visibility.update((path.a + path.b) * .5f), 128);
    }
    const auto again = visibility.update(level.start);
    check(std::equal(expected.begin(), expected.end(), again.polygon.begin(), again.polygon.end()),
          "Returning to the same position restores the same polygon");
}
} // namespace

int main()
{
    openBoard();
    junction();
    narrowOpening();
    generatedMaze();
    return failures ? 1 : 0;
}

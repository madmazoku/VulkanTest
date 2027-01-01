#include "level/contour.h"
#include "level/geometry2d.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <cstddef>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

namespace vt
{
std::vector<glm::vec2> circleDirections(int sides)
{
    assert(sides >= 4 && sides % 4 == 0);
    std::vector<glm::vec2> directions;
    directions.reserve(sides);
    for (int i = 0; i < sides; ++i)
    {
        const float a = glm::two_pi<float>() * float(i) / sides;
        directions.emplace_back(std::cos(a), std::sin(a));
    }
    directions[0] = {1, 0};
    directions[sides / 4] = {0, 1};
    directions[sides / 2] = {-1, 0};
    directions[3 * sides / 4] = {0, -1};
    return directions;
}

std::vector<glm::vec2> circleContour(glm::vec2 center, float radius, std::span<const glm::vec2> directions)
{
    std::vector<glm::vec2> contour;
    contour.reserve(directions.size());
    for (const auto direction : directions)
        contour.push_back(center + radius * direction);
    return contour;
}

bool contourContains(std::span<const glm::vec2> contour, glm::vec2 point)
{
    // Count the sides that a ray towards +X crosses.
    bool inside = false;
    for (std::size_t i = 0; i < contour.size(); ++i)
    {
        const glm::dvec2 a(contour[i]), b(contour[(i + 1) % contour.size()]);
        if ((a.y > point.y) != (b.y > point.y) && point.x < a.x + (point.y - a.y) * (b.x - a.x) / (b.y - a.y))
            inside = !inside;
    }
    return inside;
}

glm::vec2 nearestOnContour(std::span<const glm::vec2> contour, glm::vec2 point)
{
    auto nearest = contour.front();
    for (std::size_t i = 0; i < contour.size(); ++i)
    {
        const auto p = nearestPoint(point, {contour[i], contour[(i + 1) % contour.size()]});
        if (glm::distance(point, p) < glm::distance(point, nearest))
            nearest = p;
    }
    return nearest;
}

float contourArea(std::span<const glm::vec2> contour)
{
    // Measure from a corner to keep the precision far from the middle of the board.
    double doubled = 0;
    for (std::size_t i = 1; i + 1 < contour.size(); ++i)
    {
        const auto a = glm::dvec2(contour[i]) - glm::dvec2(contour[0]),
                   b = glm::dvec2(contour[i + 1]) - glm::dvec2(contour[0]);
        doubled += a.x * b.y - a.y * b.x;
    }
    return float(.5 * doubled);
}

glm::vec2 contourCentroid(std::span<const glm::vec2> contour)
{
    double doubled = 0;
    glm::dvec2 sum(0);
    for (std::size_t i = 1; i + 1 < contour.size(); ++i)
    {
        const auto a = glm::dvec2(contour[i]) - glm::dvec2(contour[0]),
                   b = glm::dvec2(contour[i + 1]) - glm::dvec2(contour[0]);
        const double part = a.x * b.y - a.y * b.x;
        doubled += part;
        sum += part * (a + b);
    }
    return glm::vec2(glm::dvec2(contour[0]) + sum / (3 * doubled));
}

glm::vec2 inwardNormal(glm::vec2 a, glm::vec2 b)
{
    const auto along = glm::normalize(b - a);
    return {-along.y, along.x};
}

glm::vec2 cornerOffset(glm::vec2 firstNormal, glm::vec2 secondNormal)
{
    return (firstNormal + secondNormal) / (1 + glm::dot(firstNormal, secondNormal));
}

std::vector<glm::vec2> insetContour(std::span<const glm::vec2> contour, float distance)
{
    std::vector<glm::vec2> result;
    result.reserve(contour.size());
    const auto n = contour.size();
    for (std::size_t i = 0; i < n; ++i)
        result.push_back(contour[i] +
                         distance * cornerOffset(inwardNormal(contour[(i + n - 1) % n], contour[i]),
                                                 inwardNormal(contour[i], contour[(i + 1) % n])));
    return result;
}

namespace
{
// Gentle turns of a line stay in one contour.
std::vector<glm::vec2> strokePiece(std::span<const glm::vec2> line, float halfWidth)
{
    constexpr int capSteps = 16;
    std::vector<glm::vec2> normals; // To the left of the line.
    for (std::size_t i = 0; i + 1 < line.size(); ++i)
        normals.push_back(inwardNormal(line[i], line[i + 1]));
    std::vector<glm::vec2> offsets{normals.front()};
    for (std::size_t i = 0; i + 1 < normals.size(); ++i)
        offsets.push_back(cornerOffset(normals[i], normals[i + 1]));
    offsets.push_back(normals.back());

    std::vector<glm::vec2> contour;
    const auto addCap = [&](glm::vec2 end, glm::vec2 from)
    {
        const glm::vec2 forward{-from.y, from.x};
        for (int i = 1; i < capSteps; ++i)
        {
            const float angle = glm::pi<float>() * float(i) / capSteps;
            contour.push_back(end + halfWidth * (std::cos(angle) * from + std::sin(angle) * forward));
        }
    };
    for (std::size_t i = 0; i < line.size(); ++i)
        contour.push_back(line[i] - halfWidth * offsets[i]);
    addCap(line.back(), -normals.back());
    for (std::size_t i = line.size(); i-- > 0;)
        contour.push_back(line[i] + halfWidth * offsets[i]);
    addCap(line.front(), normals.front());
    return contour;
}

// The last point of the piece that starts at the first one. Its inner side must not fold over at a turn.
std::size_t endOfPiece(std::span<const glm::vec2> line, float halfWidth)
{
    constexpr float sharpTurn = .9f; // Cosine.
    const auto start = inwardNormal(line[0], line[1]);
    float shortened = 0; // How much the previous turn takes from the inner side.
    std::size_t last = 1;
    for (; last + 1 < line.size(); ++last)
    {
        const auto normal = inwardNormal(line[last - 1], line[last]),
                   next = inwardNormal(line[last], line[last + 1]);
        const float turn = glm::dot(normal, next);
        if (turn < sharpTurn || glm::dot(start, next) < 0)
            break;
        const float cut = halfWidth * std::sqrt(std::max(0.f, 1 - turn) / (1 + turn));
        if (glm::distance(line[last - 1], line[last]) <= shortened + cut ||
            glm::distance(line[last], line[last + 1]) <= cut)
            break;
        shortened = cut;
    }
    return last;
}
} // namespace

std::vector<std::vector<glm::vec2>> strokeContours(std::span<const glm::vec2> line, float halfWidth)
{
    constexpr float shortestStep = 1.e-5f;
    std::vector<glm::vec2> points;
    for (const auto p : line)
        if (points.empty() || !(glm::distance(points.back(), p) < shortestStep))
            points.push_back(p);
    if (points.size() == 1)
        return {circleContour(points.front(), halfWidth, circleDirections(32))};
    std::vector<std::vector<glm::vec2>> contours;
    for (auto rest = std::span<const glm::vec2>(points); rest.size() > 1;)
    {
        const auto last = endOfPiece(rest, halfWidth);
        contours.push_back(strokePiece(rest.first(last + 1), halfWidth));
        rest = rest.subspan(last);
    }
    return contours;
}
} // namespace vt

#include "level/contour.h"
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
} // namespace vt

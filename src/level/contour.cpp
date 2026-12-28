#include "level/contour.h"
#include <cassert>
#include <cmath>
#include <cstddef>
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
} // namespace vt

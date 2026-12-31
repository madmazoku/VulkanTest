#include "level/contour.h"
#include "level/geometry2d.h"
#include "level_checks.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace vt::checks
{
void lineContourChecks()
{
    constexpr float halfWidth = .18f;
    // A gentle bow, a right angle, a hairpin and a curl tighter than the line is wide.
    std::vector<std::vector<glm::vec2>> lines{{{-2, 0}, {-1, .1f}, {0, .15f}, {1, .1f}, {2, 0}},
                                              {{-1, -1}, {-1, 1}, {1, 1}},
                                              {{-1, 0}, {1, 0}, {-1, .1f}},
                                              {{0, 0}, {0, 0}}};
    auto& curl = lines.emplace_back();
    for (int i = 0; i <= 24; ++i)
        curl.push_back(.1f * glm::vec2(std::cos(.2f * float(i)), std::sin(.2f * float(i))));
    for (const auto& line : lines)
    {
        const auto contours = strokeContours(line, halfWidth);
        bool forward = !contours.empty();
        for (const auto& contour : contours)
            forward &= contourArea(contour) > 0;
        expect(forward, "Every piece of a thick line is a counterclockwise contour");
        bool same = true;
        for (int y = -60; y <= 60; ++y)
            for (int x = -60; x <= 60; ++x)
            {
                const auto p = .04f * glm::vec2(x, y) + glm::vec2(.011f, .013f);
                float distance = 100;
                for (std::size_t i = 0; i + 1 < line.size(); ++i)
                    distance = std::min(distance, distanceTo(p, {line[i], line[i + 1]}));
                if (std::abs(distance - halfWidth) < .01f)
                    continue;
                const bool inside = std::ranges::any_of(contours, [&](const auto& contour)
                                                        { return contourContains(contour, p); });
                same &= inside == (distance < halfWidth);
            }
        expect(same, "The pieces of a thick line cover its whole width through every turn");
    }
    expect(strokeContours(lines[0], halfWidth).size() == 1, "A gentle line stays in one piece");
}
} // namespace vt::checks

#include "generator/blob.h"
#include "generator/outline_tracer.h"
#include "level/contour.h"
#include <algorithm>
#include <cassert>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <utility>

namespace vt
{
namespace
{
constexpr float sharpness = 12; // Per metre. Lower values fill the notches between the discs more.
constexpr float gridStep = .1f, sideLength = .1f;

// Zero on the outline and positive inside. Every disc adds to the field, so it is smooth between them.
float blobField(std::span<const Disc> discs, glm::vec2 p)
{
    float sum = 0;
    for (const auto& disc : discs)
        sum += std::exp(sharpness * (disc.radius - glm::distance(p, disc.center)));
    return std::log(std::max(sum, 1.e-30f)); // Far away the sum vanishes.
}

// The same closed line with corners at equal distances along it.
std::vector<glm::vec2> evenSides(std::span<const glm::vec2> outline)
{
    float length = 0;
    for (std::size_t i = 0; i < outline.size(); ++i)
        length += glm::distance(outline[i], outline[(i + 1) % outline.size()]);
    const int count = std::max(3, int(std::lround(length / sideLength)));
    std::vector<glm::vec2> result;
    float passed = 0; // Up to the start of the current side.
    std::size_t side = 0;
    for (int i = 0; i < count; ++i)
    {
        const float along = length * float(i) / float(count);
        for (;; ++side)
        {
            const auto a = outline[side], b = outline[(side + 1) % outline.size()];
            const float size = glm::distance(a, b);
            if (along <= passed + size || side + 1 == outline.size())
            {
                result.push_back(size > 0 ? glm::mix(a, b, std::min(1.f, (along - passed) / size)) : a);
                break;
            }
            passed += size;
        }
    }
    return result;
}
} // namespace

float blobSwell(std::size_t discs)
{
    return std::log(float(discs)) / sharpness;
}

std::vector<glm::vec2> blobContour(std::span<const Disc> discs)
{
    assert(!discs.empty());
    glm::vec2 low = discs.front().center, high = low;
    for (const auto& disc : discs)
    {
        low = glm::min(low, disc.center - disc.radius);
        high = glm::max(high, disc.center + disc.radius);
    }
    const float margin = blobSwell(discs.size()) + gridStep;
    low -= margin;
    const auto size = glm::ivec2(glm::ceil((high + margin - low) / gridStep)) + 1;
    std::vector<float> values;
    values.reserve(std::size_t(size.x) * std::size_t(size.y));
    for (int y = 0; y < size.y; ++y)
        for (int x = 0; x < size.x; ++x)
            values.push_back(blobField(discs, low + gridStep * glm::vec2(x, y)));
    const auto outlines = traceOutlines(size, std::move(values));
    // Discs in a ring leave a hole in the middle. The largest outline goes around everything.
    const auto outer = std::max_element(outlines.begin(), outlines.end(), [](const auto& a, const auto& b)
                                        { return contourArea(a) < contourArea(b); });
    std::vector<glm::vec2> outline;
    for (const auto p : *outer)
        outline.push_back(low + gridStep * p);
    return evenSides(outline);
}
} // namespace vt

#include "board/floor_pattern.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <random>
#include <vector>

namespace vt
{
namespace
{
float interpolate(const FloorPattern::Samples& samples, int x, int y, glm::vec2 f)
{
    const int row = y * FloorPattern::side + x;
    return glm::mix(glm::mix(samples[row], samples[row + 1], f.x),
                    glm::mix(samples[row + FloorPattern::side], samples[row + FloorPattern::side + 1], f.x),
                    f.y);
}

// A strict comparison against this sample admits at most 'allowed' entries.
float cutoff(std::vector<float>& values, std::size_t allowed)
{
    if (values.empty())
        return 2.f;
    auto it = values.end() - 1 - static_cast<std::ptrdiff_t>(std::min(allowed, values.size() - 1));
    std::nth_element(values.begin(), it, values.end());
    return *it;
}
} // namespace

FloorPattern::FloorPattern(const LevelDefinition& level) : halfSize_(level.halfSize)
{
    if (!level.floorPatternSeed)
        return;
    std::mt19937 random(*level.floorPatternSeed);
    const auto bits = random();
    const glm::vec2 offset = glm::vec2(bits & 65535u, bits >> 16) / 256.f;
    const glm::vec2 extent = 2.f * halfSize_;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
        {
            const glm::vec2 world = extent * (glm::vec2(x, y) / float(side - 1) - .5f);
            samples_[y * side + x] = glm::perlin(world / 5.f + offset);
        }

    constexpr int divisions = 4;
    constexpr int cells = (side - 1) * divisions;
    std::vector<float> floorSamples, upperBounds;
    floorSamples.reserve(cells * cells);
    upperBounds.reserve(cells * cells);
    for (int y = 0; y < cells; ++y)
        for (int x = 0; x < cells; ++x)
        {
            const int col = x / divisions, row = y / divisions;
            const glm::vec2 lo = glm::vec2(x % divisions, y % divisions) / float(divisions);
            const glm::vec2 hi = lo + 1.f / divisions;
            const glm::vec2 world = extent * ((glm::vec2(x, y) + .5f) / float(cells) - .5f);
            const bool inHole = std::any_of(level.holes.begin(), level.holes.end(),
                                            [&](const BoardHole& hole)
                                            {
                                                const auto d = world - hole.center;
                                                return glm::dot(d, d) < hole.radius * hole.radius;
                                            });
            if (!inHole)
                floorSamples.push_back(interpolate(samples_, col, row, (lo + hi) * .5f));
            // A bilinear cell reaches its maximum at a corner. Counting entire potential
            // subcells (even over holes) conservatively bounds the painted area.
            upperBounds.push_back(std::max(
                {interpolate(samples_, col, row, lo), interpolate(samples_, col, row, {hi.x, lo.y}),
                 interpolate(samples_, col, row, {lo.x, hi.y}), interpolate(samples_, col, row, hi)}));
        }
    float availableArea = extent.x * extent.y;
    for (const auto& hole : level.holes)
        availableArea -= glm::pi<float>() * hole.radius * hole.radius;
    const float floorFraction = std::clamp(availableArea / (extent.x * extent.y), 0.f, 1.f);
    const float threshold =
        floorSamples.empty()
            ? 2.f
            : std::max(
                  cutoff(floorSamples, static_cast<std::size_t>(floorSamples.size() * .18)),
                  cutoff(upperBounds, static_cast<std::size_t>(upperBounds.size() * .30 * floorFraction)));
    for (auto& value : samples_)
        value -= threshold;
}

bool FloorPattern::roughAt(glm::vec2 position) const
{
    const glm::vec2 grid = glm::clamp(position / (2.f * halfSize_) + .5f, 0.f, 1.f) * float(side - 1);
    const auto cell = glm::min(glm::ivec2(grid), glm::ivec2(side - 2));
    return interpolate(samples_, cell.x, cell.y, grid - glm::vec2(cell)) > 0;
}

bool FloorPattern::roughInBox(glm::vec2 low, glm::vec2 high) const
{
    // A bilinear patch reaches its maximum at a corner. Include the intersections
    // with lattice lines so even a thin tongue of gravel inside the box is found.
    const auto scale = float(side - 1) / (2.f * halfSize_);
    const auto lo = glm::clamp((low + halfSize_) * scale, 0.f, float(side - 1));
    const auto hi = glm::clamp((high + halfSize_) * scale, 0.f, float(side - 1));
    for (int y = int(lo.y); y <= int(std::ceil(hi.y)); ++y)
        for (int x = int(lo.x); x <= int(std::ceil(hi.x)); ++x)
        {
            const auto p = glm::clamp(glm::vec2(x, y), lo, hi);
            const auto cell = glm::min(glm::ivec2(p), glm::ivec2(side - 2));
            if (interpolate(samples_, cell.x, cell.y, p - glm::vec2(cell)) > 0)
                return true;
        }
    return false;
}
} // namespace vt

#include "generator/gravel_patches.h"
#include "generator/outline_tracer.h"
#include "level/area_outline.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/gtc/noise.hpp>
#include <random>
#include <utility>

namespace vt
{
namespace
{
constexpr int side = 32;     // Noise nodes along each axis of the board.
constexpr int divisions = 4; // Steps of the outline between two nodes.
constexpr int cells = (side - 1) * divisions;
constexpr float overhang = .75f; // The frame hides the outlines closed this far outside the board.

// Positive samples are gravel.
using Samples = std::array<float, side * side>;

float interpolate(const Samples& samples, int x, int y, glm::vec2 f)
{
    const int row = y * side + x;
    return glm::mix(glm::mix(samples[row], samples[row + 1], f.x),
                    glm::mix(samples[row + side], samples[row + side + 1], f.x), f.y);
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

Samples gravelNoise(const LevelLayout& level, std::uint32_t seed)
{
    std::mt19937 random(seed);
    const auto bits = random();
    const glm::vec2 offset = glm::vec2(bits & 65535u, bits >> 16) / 256.f;
    const glm::vec2 extent = 2.f * level.halfSize;
    Samples samples;
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
        {
            const glm::vec2 world = extent * (glm::vec2(x, y) / float(side - 1) - .5f);
            samples[y * side + x] = glm::perlin(world / 5.f + offset);
        }

    // Pits and floors with a surface of their own show no gravel.
    auto openings = outlinesOf(level, SurfaceLevel::Pit);
    for (auto& outline : outlinesOf(level, SurfaceLevel::Floor))
        if (outline.fill)
            openings.push_back(std::move(outline));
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
            if (std::none_of(openings.begin(), openings.end(),
                             [&](const AreaOutline& opening) { return opening.contains(world); }))
                floorSamples.push_back(interpolate(samples, col, row, (lo + hi) * .5f));
            // A bilinear cell reaches its maximum at a corner. Counting entire potential
            // subcells (even over openings) conservatively bounds the painted area.
            upperBounds.push_back(
                std::max({interpolate(samples, col, row, lo), interpolate(samples, col, row, {hi.x, lo.y}),
                          interpolate(samples, col, row, {lo.x, hi.y}), interpolate(samples, col, row, hi)}));
        }
    float availableArea = extent.x * extent.y;
    for (const auto& opening : openings)
        availableArea -= contourArea(opening.outline);
    const float floorFraction = std::clamp(availableArea / (extent.x * extent.y), 0.f, 1.f);
    const float threshold =
        floorSamples.empty()
            ? 2.f
            : std::max(
                  cutoff(floorSamples, static_cast<std::size_t>(floorSamples.size() * .18)),
                  cutoff(upperBounds, static_cast<std::size_t>(upperBounds.size() * .30 * floorFraction)));
    for (auto& value : samples)
        value -= threshold;
    return samples;
}
} // namespace

BoardArea gravelPatches(const LevelLayout& level, std::uint32_t seed)
{
    const auto samples = gravelNoise(level, seed);
    const glm::vec2 step = 2.f * level.halfSize / float(cells);
    const int margin = int(std::ceil(overhang / std::min(step.x, step.y))) + 1;
    const int nodes = cells + 1 + 2 * margin;
    std::vector<float> values(nodes * nodes, -1.f);
    for (int y = 1; y + 1 < nodes; ++y)
        for (int x = 1; x + 1 < nodes; ++x)
        {
            // Patches continue straight on under the frame.
            const auto p = glm::clamp(glm::ivec2(x, y) - margin, 0, cells);
            const auto cell = glm::min(p / divisions, glm::ivec2(side - 2));
            values[y * nodes + x] =
                interpolate(samples, cell.x, cell.y, glm::vec2(p) / float(divisions) - glm::vec2(cell));
        }
    BoardArea gravel{BoardMaterial::Gravel, traceOutlines(glm::ivec2(nodes), std::move(values))};
    for (auto& outline : gravel.contours)
        for (auto& point : outline)
            point = (point - float(margin)) * step - level.halfSize;
    return gravel;
}
} // namespace vt

#include "level/gravel_patches.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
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
                floorSamples.push_back(interpolate(samples, col, row, (lo + hi) * .5f));
            // A bilinear cell reaches its maximum at a corner. Counting entire potential
            // subcells (even over holes) conservatively bounds the painted area.
            upperBounds.push_back(
                std::max({interpolate(samples, col, row, lo), interpolate(samples, col, row, {hi.x, lo.y}),
                          interpolate(samples, col, row, {lo.x, hi.y}), interpolate(samples, col, row, hi)}));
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
    for (auto& value : samples)
        value -= threshold;
    return samples;
}

// Closed zero lines of a field on a regular grid, with positive values on their left.
// The outermost nodes must be negative.
class OutlineTracer
{
  public:
    OutlineTracer(glm::ivec2 size, std::vector<float> values)
        : size_(size), values_(std::move(values)), next_(2 * values_.size(), -1)
    {
    }

    // In grid coordinates.
    std::vector<std::vector<glm::vec2>> trace()
    {
        for (int y = 0; y + 1 < size_.y; ++y)
            for (int x = 0; x + 1 < size_.x; ++x)
                crossCell(x, y);
        std::vector<std::vector<glm::vec2>> outlines;
        for (std::size_t first = 0; first < next_.size(); ++first)
        {
            if (next_[first] < 0)
                continue;
            auto& outline = outlines.emplace_back();
            for (int edge = int(first); next_[edge] >= 0; edge = std::exchange(next_[edge], -1))
                outline.push_back(crossing(edge));
        }
        return outlines;
    }

  private:
    // Edges are numbered by their first node: even towards +X, odd towards +Y.
    void crossCell(int x, int y)
    {
        const int node = y * size_.x + x;
        // Counterclockwise. Edge i joins corners i and i + 1.
        const std::array<int, 4> corners{node, node + 1, node + size_.x + 1, node + size_.x};
        const std::array<int, 4> edges{2 * node, 2 * (node + 1) + 1, 2 * (node + size_.x), 2 * node + 1};
        const auto inside = [&](int i) { return values_[corners[i % 4]] > 0; };
        float sum = 0;
        for (const int corner : corners)
            sum += values_[corner];
        // When both diagonals cross, the middle tells which two corners are connected.
        const int turn = sum > 0 ? 1 : 3;
        for (int i = 0; i < 4; ++i)
        {
            if (!inside(i) || inside(i + 1))
                continue;
            int entry = (i + turn) % 4;
            while (inside(entry) || !inside(entry + 1))
                entry = (entry + turn) % 4;
            next_[edges[i]] = edges[entry];
        }
    }

    glm::vec2 crossing(int edge) const
    {
        const int node = edge / 2;
        const float a = values_[node], b = values_[edge % 2 ? node + size_.x : node + 1];
        glm::vec2 point(node % size_.x, node / size_.x);
        point[edge % 2] += a / (a - b);
        return point;
    }

    glm::ivec2 size_;
    std::vector<float> values_;
    std::vector<int> next_; // The edge that the outline crosses after this one.
};
} // namespace

MaterialRegion gravelPatches(const LevelLayout& level, std::uint32_t seed)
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
    MaterialRegion gravel{BoardMaterial::Gravel, OutlineTracer(glm::ivec2(nodes), std::move(values)).trace()};
    for (auto& outline : gravel.contours)
        for (auto& point : outline)
            point = (point - float(margin)) * step - level.halfSize;
    return gravel;
}
} // namespace vt

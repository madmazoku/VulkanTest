#include "board/terrain_relief.h"
#include "level/contour.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/trigonometric.hpp>
#include <memory>
#include <utility>
#include <vector>

namespace vt
{
namespace
{
// Sample a world-aligned height grid. Extra vertices used to cut openings interpolate
// the same field; the size of the arena and the distribution of holes cannot rescale it.
class LocalRelief
{
  public:
    LocalRelief(const LevelLayout& level, const TerrainSettings& terrain, std::span<const PlacedSeat> seats)
    {
        if (terrain.relief == 0)
            return;
        origin_ = glm::ivec2(glm::floor(-level.halfSize / terrainSpacing));
        size_ = glm::ivec2(glm::ceil(level.halfSize / terrainSpacing)) - origin_ + 1;
        const auto seed = level.floorPatternSeed.value_or(0);
        const glm::vec2 offset = glm::vec2(23.7f, 51.3f) + glm::vec2(seed & 65535u, seed >> 16) / 193.f;
        const float wavelength = terrain.scale;
        const float amplitude = terrain.amplitude();
        heights_.reserve(std::size_t(size_.x) * size_.y);
        for (int y = 0; y < size_.y; ++y)
            for (int x = 0; x < size_.x; ++x)
            {
                const glm::vec2 p = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing;
                const float n = glm::clamp(glm::perlin(p / wavelength + offset) / .60f, -1.f, 1.f);
                heights_.push_back(amplitude * n * (1.5f - .5f * n * n));
            }

        std::vector<Pad> pads;
        for (const auto& seat : seats)
            pads.push_back({&seat.rim, meanHeight(seat.rim.outline)});
        joinNearbyPads(pads);
        for (const auto& pad : pads)
            blend(pad);
    }

    float height(glm::vec2 p) const
    {
        if (heights_.empty())
            return 0;
        const glm::vec2 grid =
            glm::clamp(p / terrainSpacing - glm::vec2(origin_), glm::vec2(0), glm::vec2(size_ - 1));
        const glm::ivec2 cell = glm::min(glm::ivec2(grid), size_ - 2);
        const glm::vec2 f = grid - glm::vec2(cell);
        const auto i = std::size_t(cell.y) * size_.x + cell.x;
        // The floor quad has a lower-left to upper-right diagonal. Samples
        // inserted by a cut must stay on that exact triangle, not a bilinear patch.
        const float a = heights_[i], b = heights_[i + 1], c = heights_[i + size_.x + 1],
                    d = heights_[i + size_.x];
        return f.x >= f.y ? a + f.x * (b - a) + f.y * (c - b) : a + f.y * (d - a) + f.x * (c - d);
    }

  private:
    struct Pad
    {
        const Outline* rim;
        float elevation;
    };
    // The diagonal of one grid cell protects all triangles touching a
    // cut, including narrow ones beside a nearly tangent grid line.
    static constexpr float collar = glm::root_two<float>() * terrainSpacing;
    // How far blurred() carries a value.
    static constexpr float blurReach = 2 * terrainSpacing;

    // Of the untouched relief along the rim.
    float meanHeight(std::span<const glm::vec2> rim) const
    {
        constexpr float step = .05f;
        float sum = 0, length = 0;
        for (std::size_t i = 0; i < rim.size(); ++i)
        {
            const auto a = rim[i], b = rim[(i + 1) % rim.size()];
            const float side = glm::distance(a, b);
            const int count = std::max(1, int(std::ceil(side / step)));
            for (int k = 0; k < count; ++k)
                sum += side / float(count) * height(glm::mix(a, b, (float(k) + .5f) / float(count)));
            length += side;
        }
        return sum / length;
    }

    // If the ground around one rim would run into another, both get one height.
    // Otherwise the last one could create a cliff at the first.
    static void joinNearbyPads(std::vector<Pad>& pads)
    {
        std::vector<bool> joined(pads.size());
        for (std::size_t i = 0; i < pads.size(); ++i)
        {
            if (joined[i])
                continue;
            std::vector<std::size_t> group{i};
            joined[i] = true;
            float sum = 0;
            for (std::size_t k = 0; k < group.size(); ++k)
            {
                const auto& a = pads[group[k]];
                sum += a.elevation;
                for (std::size_t j = i + 1; j < pads.size(); ++j)
                    if (!joined[j] &&
                        a.rim->closerThan(2 * collar + FloorSeat::reach + blurReach, *pads[j].rim))
                    {
                        group.push_back(j);
                        joined[j] = true;
                    }
            }
            for (const auto k : group)
                pads[k].elevation = sum / float(group.size());
        }
    }

    // Levels the ground inside the rim and beside it, and fades back to the relief around it.
    void blend(const Pad& pad)
    {
        const float reach = collar + FloorSeat::reach + blurReach;
        const auto lo = glm::max(glm::ivec2(0),
                                 glm::ivec2(glm::floor((pad.rim->low - reach) / terrainSpacing)) - origin_);
        const auto hi =
            glm::min(size_ - 1, glm::ivec2(glm::ceil((pad.rim->high + reach) / terrainSpacing)) - origin_);
        const auto box = hi - lo + 1;
        std::vector<float> away;
        away.reserve(std::size_t(box.x) * box.y);
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x)
            {
                const auto p = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing;
                away.push_back(
                    pad.rim->contains(p) ? 0.f : glm::distance(p, nearestOnContour(pad.rim->outline, p)));
            }
        // The distance has a crease in the middle of a bay, where both shores are equally near. Blurred, it
        // does not fold the ground there.
        const auto soft = blurred(away, box);
        for (std::size_t i = 0; i < away.size(); ++i)
        {
            const int x = lo.x + int(i) % box.x, y = lo.y + int(i) / box.x;
            auto& z = heights_[std::size_t(y) * size_.x + x];
            z = away[i] <= collar
                    ? pad.elevation
                    : glm::mix(pad.elevation, z, smootherStep((soft[i] - collar) / FloorSeat::reach));
        }
    }

    // Binomial weights along both axes. The edge values continue outside the field.
    static std::vector<float> blurred(std::vector<float> field, glm::ivec2 size)
    {
        constexpr std::array weights{1.f / 16, 4.f / 16, 6.f / 16, 4.f / 16, 1.f / 16};
        for (const auto step : {glm::ivec2(1, 0), glm::ivec2(0, 1)})
        {
            std::vector<float> next;
            next.reserve(field.size());
            for (int y = 0; y < size.y; ++y)
                for (int x = 0; x < size.x; ++x)
                {
                    float sum = 0;
                    for (int k = 0; k < int(weights.size()); ++k)
                    {
                        const auto p = glm::clamp(glm::ivec2(x, y) + (k - 2) * step, glm::ivec2(0), size - 1);
                        sum += weights[k] * field[std::size_t(p.y) * size.x + p.x];
                    }
                    next.push_back(sum);
                }
            field = std::move(next);
        }
        return field;
    }

    glm::ivec2 origin_{0}, size_{0};
    std::vector<float> heights_;
};

} // namespace

GroundHeight groundHeight(const LevelLayout& level, const TerrainSettings& terrain,
                          std::span<const PlacedSeat> seats)
{
    const auto relief = std::make_shared<const LocalRelief>(level, terrain, seats);
    return [relief, shapes = std::vector<PlacedSeat>(seats.begin(), seats.end())](glm::vec2 p)
    {
        float shape = 0;
        for (const auto& seat : shapes)
            shape += seat.shapeHeight(p);
        return relief->height(p) + shape;
    };
}

// The same final vertex heights feed collision, decals, camera queries and both render passes.
float shapeFloor(const GroundHeight& ground, std::span<glm::vec3> vertices,
                 std::span<BoardMeshTriangle> triangles)
{
    for (auto& v : vertices)
        v.z += ground(glm::vec2(v));
    float maxGradient = 0;
    for (auto& tri : triangles)
    {
        const auto [a, b, c] = tri.vertices;
        tri.normal = glm::normalize(glm::cross(vertices[b] - vertices[a], vertices[c] - vertices[a]));
        if (tri.surface == BoardSurface::Floor && tri.owner.part == BoardPart::Terrain)
            maxGradient = std::max(maxGradient, glm::length(glm::vec2(tri.normal)) / tri.normal.z);
    }
    return glm::degrees(std::atan(maxGradient));
}
} // namespace vt

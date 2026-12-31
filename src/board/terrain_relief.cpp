#include "board/terrain_relief.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/gtc/noise.hpp>
#include <glm/trigonometric.hpp>
#include <memory>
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

        for (const auto& seat : seats)
            pads_.push_back(fitPad(seat, terrain.relief));
        joinNearbyPads();
        for (const auto& pad : pads_)
            blend(pad);
    }

    float height(glm::vec2 p) const
    {
        for (const auto& pad : pads_)
        {
            const auto delta = p - pad.center;
            const float distance = glm::length(delta);
            if (distance < pad.radius)
            {
                const float t = (distance - pad.rim) / (pad.radius - pad.rim);
                return pad.elevation + glm::dot(pad.slope, delta) * smootherStep(t);
            }
        }
        return rawHeight(p);
    }

  private:
    struct Pad
    {
        glm::vec2 center;
        float radius, elevation;
        glm::vec2 slope;
        float rim, slopeLimit;
    };
    std::vector<Pad> pads_;
    // The diagonal of one grid cell protects all triangles touching a
    // cut, including narrow ones beside a nearly tangent grid line.
    static constexpr float collar = glm::root_two<float>() * terrainSpacing;
    static constexpr float fadeWidth = 1.2f;

    Pad fitPad(const FloorSeat& seat, float relief) const
    {
        // Sample the untouched cut at equal arc lengths. The grid adds extra
        // vertices to some chords, so averaging mesh vertices would bias the fit.
        constexpr int samples = 128;
        const float cut = seat.socketRadius();
        float sum = 0;
        glm::vec2 moment(0);
        for (int i = 0; i < samples / 2; ++i)
        {
            const float angle = glm::two_pi<float>() * i / samples;
            const glm::vec2 direction(std::cos(angle), std::sin(angle));
            const float a = rawHeight(seat.center + cut * direction);
            const float b = rawHeight(seat.center - cut * direction);
            sum += a + b;
            moment += (a - b) * direction;
        }

        // Least-squares plane on a circle. Opposite samples cancel the offset
        // and each direction component has mean square 1/2.
        auto slope = moment * (2.f / (samples * cut));

        // The apron height is the fitted plane's offset times smootherStep(t).
        // The quintic derivative is at most 15/8; bound the complete gradient
        // (including the slope of the plane) to leave room for ordinary tilt.
        constexpr float grade = .32f;
        constexpr float maxWeightSlope = 15.f / 8.f;
        const float width = FloorSeat::apronWidth * seat.radius;
        const float limit =
            grade / (1 + maxWeightSlope * cut / width) * (relief / TerrainSettings::maxRelief);
        const float steepness = glm::length(slope);
        if (steepness > limit)
            slope *= limit / steepness;
        return {seat.center, cut, sum / samples, slope, seat.rim * seat.radius, limit};
    }

    void joinNearbyPads()
    {
        // If one approach would run into another cut, fit one common
        // plane. Otherwise the last site could create a cliff at the first.
        std::vector<bool> fitted(pads_.size());
        for (std::size_t i = 0; i < pads_.size(); ++i)
        {
            if (fitted[i])
                continue;
            std::vector<std::size_t> group{i};
            fitted[i] = true;
            for (std::size_t k = 0; k < group.size(); ++k)
            {
                const auto& a = pads_[group[k]];
                for (std::size_t j = i + 1; j < pads_.size(); ++j)
                {
                    const auto& b = pads_[j];
                    if (!fitted[j] &&
                        glm::distance(a.center, b.center) < a.radius + b.radius + 2 * collar + fadeWidth)
                    {
                        group.push_back(j);
                        fitted[j] = true;
                    }
                }
            }
            if (group.size() == 1)
                continue;
            glm::vec2 center(0), slope(0);
            float z = 0, limit = pads_[i].slopeLimit;
            for (auto k : group)
            {
                center += pads_[k].center;
                slope += pads_[k].slope;
                z += pads_[k].elevation;
                limit = std::min(limit, pads_[k].slopeLimit);
            }
            center /= float(group.size());
            slope /= float(group.size());
            // The same plane must satisfy the gradient bound of every apron in the group.
            const float steepness = glm::length(slope);
            if (steepness > limit)
                slope *= limit / steepness;
            for (auto k : group)
            {
                pads_[k].slope = slope;
                pads_[k].elevation = z / float(group.size()) + glm::dot(slope, pads_[k].center - center);
            }
        }
    }

    // Levels the ground under the pad and fades back to the relief around it.
    void blend(const Pad& pad)
    {
        const float reach = pad.radius + collar + fadeWidth;
        const auto lo =
            glm::max(glm::ivec2(0), glm::ivec2(glm::ceil((pad.center - reach) / terrainSpacing)) - origin_);
        const auto hi =
            glm::min(size_ - 1, glm::ivec2(glm::floor((pad.center + reach) / terrainSpacing)) - origin_);
        for (int y = lo.y; y <= hi.y; ++y)
            for (int x = lo.x; x <= hi.x; ++x)
            {
                const auto delta = glm::vec2(origin_ + glm::ivec2(x, y)) * terrainSpacing - pad.center;
                const float weight = smootherStep((glm::length(delta) - pad.radius - collar) / fadeWidth);
                auto& z = heights_[std::size_t(y) * size_.x + x];
                z = glm::mix(pad.elevation + glm::dot(pad.slope, delta), z, weight);
            }
    }
    float rawHeight(glm::vec2 p) const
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

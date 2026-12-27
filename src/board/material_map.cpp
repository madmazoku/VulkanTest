#include "board/material_map.h"
#include <algorithm>
#include <cmath>

namespace vt
{
namespace
{
using gpu::materialReach;

std::uint32_t pack(const MaterialMap::Place& place)
{
    const auto depth = static_cast<std::uint32_t>(std::lround(place.depth / materialReach * 65535.f));
    return static_cast<std::uint32_t>(place.material) | static_cast<std::uint32_t>(place.neighbor) << 8 |
           depth << 16;
}
} // namespace

MaterialMap::MaterialMap(const LevelLayout& level)
    : halfSize_(level.halfSize), size_(glm::max(glm::ivec2(glm::ceil(2.f * level.halfSize / spacing)), 1) + 1)
{
    std::vector<Place> places(std::size_t(size_.x) * size_.y,
                              {BoardMaterial::Smooth, BoardMaterial::Smooth, materialReach});
    // Later regions cover earlier ones.
    for (const auto& region : level.materialRegions)
    {
        const auto distances = distancesTo(region);
        for (std::size_t i = 0; i < places.size(); ++i)
        {
            auto& place = places[i];
            const float inside = distances[i];
            if (place.material == region.material)
                place.depth = std::max(place.depth, inside); // Both areas grow into one.
            else if (inside > 0)
                place = {region.material, inside < materialReach ? place.material : region.material, inside};
            else if (-inside < place.depth)
            {
                place.neighbor = region.material;
                place.depth = -inside;
            }
        }
    }
    nodes_.reserve(places.size());
    for (const auto& place : places)
        nodes_.push_back(pack(place));
}

std::vector<float> MaterialMap::distancesTo(const MaterialRegion& region) const
{
    std::vector<float> distances(std::size_t(size_.x) * size_.y, materialReach);
    std::vector<char> crossed(distances.size(), 0); // Changes between outside and inside along a row.
    const glm::vec2 step = 2.f * halfSize_ / glm::vec2(size_ - 1);
    for (const auto& contour : region.contours)
        for (std::size_t i = 0; i < contour.size(); ++i)
        {
            const MazeSegment side{contour[i], contour[(i + 1) % contour.size()]};
            const auto low = glm::ivec2(glm::floor(toGrid(glm::min(side.a, side.b) - materialReach)));
            const auto high = glm::ivec2(glm::ceil(toGrid(glm::max(side.a, side.b) + materialReach)));
            for (int y = low.y; y <= high.y; ++y)
            {
                const auto row = distances.begin() + std::ptrdiff_t(y) * size_.x;
                for (int x = low.x; x <= high.x; ++x)
                    row[x] = std::min(row[x], distanceTo(position({x, y}), side));
                const float height = position({0, y}).y;
                if ((side.a.y > height) == (side.b.y > height))
                    continue;
                const float cut =
                    side.a.x + (height - side.a.y) * (side.b.x - side.a.x) / (side.b.y - side.a.y);
                const float first = std::max(std::ceil((cut + halfSize_.x) / step.x), 0.f);
                if (first < float(size_.x))
                {
                    auto& change = crossed[std::size_t(y) * size_.x + std::size_t(first)];
                    change = !change;
                }
            }
        }
    for (int y = 0; y < size_.y; ++y)
    {
        bool inside = false;
        for (int x = 0; x < size_.x; ++x)
        {
            const std::size_t i = std::size_t(y) * size_.x + x;
            if (crossed[i])
                inside = !inside;
            if (!inside)
                distances[i] = -distances[i];
        }
    }
    return distances;
}

// Between two materials the border is where their weighted depths are equal.
MaterialMap::Place MaterialMap::at(glm::vec2 point) const
{
    const auto grid = toGrid(point);
    const auto cell = glm::min(glm::ivec2(grid), size_ - 2);
    const auto f = grid - glm::vec2(cell);
    const int node = cell.y * size_.x + cell.x;
    const std::array<Place, 4> corners{unpack(nodes_[node]), unpack(nodes_[node + 1]),
                                       unpack(nodes_[node + size_.x]), unpack(nodes_[node + size_.x + 1])};
    const std::array<float, 4> weights{(1 - f.x) * (1 - f.y), f.x * (1 - f.y), (1 - f.x) * f.y, f.x * f.y};
    std::array<float, 4> shares{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            if (corners[i].material == corners[j].material)
                shares[i] += weights[j] * corners[j].depth;
    const auto best = std::max_element(shares.begin(), shares.end()) - shares.begin();
    Place result{corners[best].material, corners[best].material, 0};
    float second = -1, nearest = materialReach;
    for (int i = 0; i < 4; ++i)
        if (corners[i].material != result.material && shares[i] > second)
        {
            second = shares[i];
            result.neighbor = corners[i].material;
        }
    if (second < 0)
        for (const auto& corner : corners)
            if (corner.depth < nearest)
            {
                nearest = corner.depth;
                result.neighbor = corner.neighbor;
            }
    result.depth = shares[best] - std::max(second, 0.f);
    return result;
}

MaterialMap::Place MaterialMap::unpack(std::uint32_t node)
{
    return {static_cast<BoardMaterial>(node & 255u), static_cast<BoardMaterial>(node >> 8 & 255u),
            float(node >> 16) / 65535.f * materialReach};
}

glm::vec2 MaterialMap::toGrid(glm::vec2 point) const
{
    return glm::clamp(point / (2.f * halfSize_) + .5f, 0.f, 1.f) * glm::vec2(size_ - 1);
}

glm::vec2 MaterialMap::position(glm::ivec2 node) const
{
    return 2.f * halfSize_ * (glm::vec2(node) / glm::vec2(size_ - 1) - .5f);
}
} // namespace vt

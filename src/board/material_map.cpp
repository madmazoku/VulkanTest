#include "board/material_map.h"
#include "level/area_fill.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <limits>
#include <utility>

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
// A layer covers earlier materials. Positive distance is inside its outline.
void paint(MaterialMap::Place& place, BoardMaterial material, float inside)
{
    if (place.material == material)
        place.depth = std::max(place.depth, std::min(inside, materialReach));
    else if (inside >= 0)
        place = {material, material, std::min(inside, materialReach)};
    else
        place.depth = std::min(place.depth, -inside);
}

// The contours to paint. A surface of its own shows its material up to the edge and a little around it,
// because the materials of the map blend across a border.
std::vector<std::vector<glm::vec2>> paintedContours(const SurfaceMaterial& material, const BoardArea& area)
{
    constexpr float footing = .08f;
    if (!material.fill)
        return area.contours;
    std::vector<std::vector<glm::vec2>> contours;
    for (const auto& contour : area.contours)
        for (const auto& piece : material.fill->footprint(contour))
            contours.push_back(insetContour(piece, -footing));
    return contours;
}
} // namespace

MaterialMap::MaterialMap(const LevelLayout& level)
    : halfSize_(level.halfSize), size_(glm::max(glm::ivec2(glm::ceil(2.f * level.halfSize / spacing)), 1) + 1)
{
    std::vector<Place> places(std::size_t(size_.x) * size_.y,
                              {BoardMaterial::Lawn, BoardMaterial::Lawn, materialReach});
    const auto cover = [&](BoardMaterial material, const std::vector<std::vector<glm::vec2>>& contours)
    {
        const auto distances = distancesTo(contours);
        for (std::size_t i = 0; i < places.size(); ++i)
            paint(places[i], material, distances[i]);
    };
    // Later areas cover earlier ones.
    for (const auto& area : level.areas)
    {
        const auto& material = materialIn(level.materials, area.material);
        if (material.level == SurfaceLevel::Floor)
            cover(area.material, paintedContours(material, area));
    }
    // The ground and the floor parts of objects use the same grid as authored areas.
    for (const auto& object : level.objects)
    {
        if (object->ground())
            cover(*object->ground(), {object->seat().rim.outline});
        for (const auto& part : object->parts())
        {
            const auto& area = part.area;
            const auto low = glm::ivec2(
                glm::floor(toGrid(glm::min(area.axis.a, area.axis.b) - area.radius - materialReach)));
            const auto high = glm::ivec2(
                glm::ceil(toGrid(glm::max(area.axis.a, area.axis.b) + area.radius + materialReach)));
            for (int y = low.y; y <= high.y; ++y)
                for (int x = low.x; x <= high.x; ++x)
                {
                    auto& place = places[std::size_t(y) * size_.x + x];
                    const float inside = area.radius - distanceTo(position({x, y}), area.axis);
                    paint(place, part.material, inside);
                }
        }
    }
    nodes_.reserve(places.size());
    for (int y = 0; y < size_.y; ++y)
        for (int x = 0; x < size_.x; ++x)
            nodes_.push_back(pack(findNeighbor(places, {x, y})));
}

// Areas can share a side. Only the finished floor shows what lies behind it: another area,
// or the same material without any border.
MaterialMap::Place MaterialMap::findNeighbor(std::span<const Place> places, glm::ivec2 node) const
{
    auto place = places[std::size_t(node.y) * size_.x + node.x];
    if (place.depth >= materialReach)
        return place;
    constexpr int window = int(materialReach / spacing) + 2;
    const auto low = glm::max(node - window, 0), high = glm::min(node + window, size_ - 1);
    const auto center = position(node);
    float nearest = std::numeric_limits<float>::infinity();
    place.neighbor = place.material;
    for (int y = low.y; y <= high.y; ++y)
        for (int x = low.x; x <= high.x; ++x)
        {
            const auto material = places[std::size_t(y) * size_.x + x].material;
            if (material == place.material)
                continue;
            const float distance = glm::distance(center, position({x, y}));
            if (distance < nearest)
            {
                nearest = distance;
                place.neighbor = material;
            }
        }
    // A real border has a node of the other material within the diagonal of a cell.
    place.depth = std::clamp(nearest - glm::root_two<float>() * spacing, place.depth, materialReach);
    return place;
}

std::vector<float> MaterialMap::distancesTo(const std::vector<std::vector<glm::vec2>>& contours) const
{
    std::vector<float> distances(std::size_t(size_.x) * size_.y, materialReach);
    std::vector<char> crossed(distances.size(), 0); // Changes between outside and inside along a row.
    const glm::vec2 step = 2.f * halfSize_ / glm::vec2(size_ - 1);
    for (const auto& contour : contours)
        for (std::size_t i = 0; i < contour.size(); ++i)
        {
            const Segment2 side{contour[i], contour[(i + 1) % contour.size()]};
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
                // Areas with this side in common get exactly the same point.
                const auto [below, above] =
                    side.a.y < side.b.y ? std::pair(side.a, side.b) : std::pair(side.b, side.a);
                const float cut = below.x + (height - below.y) * (above.x - below.x) / (above.y - below.y);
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
            // A node right on a side is inside one of the two areas that share it.
            if (!inside)
                distances[i] = std::min(-distances[i], -std::numeric_limits<float>::min());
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

void MaterialMap::paintWalls(std::span<const glm::vec3> vertices,
                             std::span<const BoardMeshTriangle> triangles, BoardMaterial frame)
{
    wallNodes_.assign(nodes_.size(), static_cast<std::uint32_t>(frame));
    for (const auto& triangle : triangles)
    {
        if (triangle.normal.z <= 0 || triangle.owner.part != BoardPart::Wall)
            continue;
        const glm::vec2 a(vertices[triangle.vertices[0]]), b(vertices[triangle.vertices[1]]),
            c(vertices[triangle.vertices[2]]);
        const auto low = glm::ivec2(glm::floor(toGrid(glm::min(a, glm::min(b, c)))));
        const auto high = glm::ivec2(glm::ceil(toGrid(glm::max(a, glm::max(b, c)))));
        for (int y = low.y; y <= high.y; ++y)
            for (int x = low.x; x <= high.x; ++x)
            {
                const auto p = position({x, y});
                const auto side = [&](glm::vec2 u, glm::vec2 v)
                { return (v.x - u.x) * (p.y - u.y) - (v.y - u.y) * (p.x - u.x); };
                if (side(a, b) >= -1.e-7f && side(b, c) >= -1.e-7f && side(c, a) >= -1.e-7f)
                    wallNodes_[std::size_t(y) * size_.x + x] = static_cast<std::uint32_t>(triangle.material);
            }
    }
}

BoardMaterial MaterialMap::wallMaterialAt(glm::vec2 point) const
{
    const glm::ivec2 node(glm::round(toGrid(point)));
    return static_cast<BoardMaterial>(wallNodes_[std::size_t(node.y) * size_.x + node.x]);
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

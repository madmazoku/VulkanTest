#include "view/garden_grid.h"
#include <algorithm>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat2x2.hpp>
#include <glm/matrix.hpp>
#include <glm/vector_relational.hpp>

namespace vt
{
GardenGrid::GardenGrid(const BoardMesh& mesh)
{
    constexpr float spacing = 1.35f;
    constexpr float reach = .48f;
    const glm::mat2 turn(.8f, .6f, -.6f, .8f);
    const auto seed = mesh.floorPatternSeed().value_or(0u) * 2654435769u;
    const auto offset = glm::vec2(seed & 65535u, seed >> 16) / 256.f;
    transform = {offset, turn[0] / spacing};
    const auto middle = turn * offset / spacing;
    const auto extent =
        (glm::abs(turn[0]) * mesh.halfSize().x + glm::abs(turn[1]) * mesh.halfSize().y) / spacing;
    const glm::ivec2 first(glm::floor(middle - extent));
    const auto count = glm::ivec2(glm::floor(middle + extent)) - first + 1;
    bounds = {first, count};
    groups.resize(count.x * count.y, gpu::GardenGroup{});
    for (int y = 0; y < count.y; ++y)
        for (int x = 0; x < count.x; ++x)
        {
            const auto cell = first + glm::ivec2(x, y);
            std::uint32_t h = std::uint32_t(cell.x) * 1597334677u ^ std::uint32_t(cell.y) * 3812015801u;
            h = (h ^ (h >> 16)) * 2246822519u;
            h = (h ^ (h >> 13)) * 3266489917u;
            h ^= h >> 16;
            const float size = glm::mix(.66f, 1.f, float((h >> 4) & 15u) / 15.f);
            const auto jitter = glm::vec2((h >> 8) & 63u, (h >> 14) & 63u) / 63.f - .5f;
            // Keep the entire stamp in its cell, including the maximum eye/light shift
            // (0.375 for the artwork + 0.08 * 1.25 for the highest petals).
            const auto center = glm::vec2(cell) + .5f + jitter * (1.f - 2.f * reach * size);
            const auto root = glm::transpose(turn) * (center * spacing) - offset;
            const float width = spacing * size;
            if (roomForPlants(mesh, root, reach * width, gravelMargin))
                groups[y * count.x + x] = {root, width, (h & 15u) | ((h >> 16) & 0xfff0u)};
        }
}

bool roomForPlants(const BoardMesh& mesh, glm::vec2 center, float radius, float gravelMargin)
{
    const float reach = radius + MazeLayout::fillet;
    if (glm::any(glm::greaterThanEqual(glm::abs(center) + reach, mesh.halfSize())))
        return false;
    for (const auto& hole : mesh.holes())
        if (glm::distance(center, hole.center) <= hole.radius + radius)
            return false;
    for (const auto& object : mesh.objects())
        if (glm::distance(center, object->seat().center) <= object->outerRadius() + radius)
            return false;
    const auto keepAway = [&](BoardMaterial material)
    {
        const auto cover = mesh.properties(material).cover;
        return cover == FloorCover::Lawn ? -1.f : radius + (cover == FloorCover::Gravel ? gravelMargin : 0.f);
    };
    if (mesh.materialMap().within(center, radius + gravelMargin, keepAway))
        return false;
    // The outline follows the upright face, including the curved ends. The foot
    // reaches a further fillet radius into the lawn.
    for (const auto& edge : mesh.wallOutline())
    {
        if (center.y + reach < std::min(edge.a.y, edge.b.y) ||
            center.y - reach > std::max(edge.a.y, edge.b.y))
            continue;
        if (distanceTo(center, edge) <= reach)
            return false;
    }
    return true;
}
} // namespace vt

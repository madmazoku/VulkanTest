#include "board/triangle_grid.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/vector_relational.hpp>

namespace vt
{
TriangleGrid::TriangleGrid(glm::vec2 halfSize)
    : halfSize_(halfSize), size_(glm::clamp(glm::ceil(2.0f * halfSize), glm::vec2(1), glm::vec2(128))),
      cells_(std::size_t(size_.x) * size_.y)
{
}

void TriangleGrid::clear()
{
    bounds_.clear();
    for (auto& cell : cells_)
        cell.clear();
}

glm::ivec2 TriangleGrid::cell(glm::vec2 point) const
{
    const glm::vec2 fraction = (point + halfSize_) / (2.0f * halfSize_);
    return glm::ivec2(glm::clamp(fraction * glm::vec2(size_), glm::vec2(0), glm::vec2(size_ - 1)));
}

std::size_t TriangleGrid::cellIndex(glm::ivec2 coordinates) const
{
    return std::size_t(coordinates.y) * size_.x + coordinates.x;
}

void TriangleGrid::add(std::span<const glm::vec3> vertices, std::span<const BoardMeshTriangle> triangles)
{
    bounds_.reserve(triangles.size());
    for (std::size_t i = bounds_.size(); i < triangles.size(); ++i)
    {
        const auto& triangle = triangles[i];
        const auto a = vertices[triangle.vertices[0]];
        const auto b = vertices[triangle.vertices[1]];
        const auto c = vertices[triangle.vertices[2]];
        const Bounds bounds{glm::min(a, glm::min(b, c)), glm::max(a, glm::max(b, c))};
        const auto first = cell(glm::vec2(bounds.minimum));
        const auto last = cell(glm::vec2(bounds.maximum));
        for (int y = first.y; y <= last.y; ++y)
            for (int x = first.x; x <= last.x; ++x)
                cells_[cellIndex({x, y})].push_back(static_cast<std::uint32_t>(bounds_.size()));
        bounds_.push_back(bounds);
    }
}

std::vector<std::uint32_t> TriangleGrid::candidates(glm::vec3 start, glm::vec3 end, float radius) const
{
    const auto minimum = glm::min(start, end) - radius;
    const auto maximum = glm::max(start, end) + radius;
    const auto first = cell(glm::vec2(minimum));
    const auto last = cell(glm::vec2(maximum));
    std::vector<std::uint32_t> result;
    for (int y = first.y; y <= last.y; ++y)
        for (int x = first.x; x <= last.x; ++x)
        {
            const auto& triangles = cells_[cellIndex({x, y})];
            for (auto index : triangles)
            {
                const auto& bounds = bounds_[index];
                if (glm::all(glm::greaterThanEqual(bounds.maximum, minimum)) &&
                    glm::all(glm::lessThanEqual(bounds.minimum, maximum)))
                    result.push_back(index);
            }
        }
    std::sort(result.begin(), result.end());
    result.erase(std::unique(result.begin(), result.end()), result.end());
    return result;
}
} // namespace vt

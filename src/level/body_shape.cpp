#include "level/body_shape.h"
#include "level/contour.h"
#include <cstddef>
#include <glm/geometric.hpp>
#include <map>
#include <tuple>
#include <utility>

namespace vt
{
BodyMesh revolve(std::span<const glm::vec2> profile, int sides)
{
    BodyMesh mesh;
    const auto directions = circleDirections(sides);
    const auto count = static_cast<std::uint32_t>(directions.size());
    // The first point of each ring. A ring on the axis has only one.
    std::vector<std::uint32_t> rings;
    for (const auto corner : profile)
    {
        rings.push_back(static_cast<std::uint32_t>(mesh.points.size()));
        if (corner.x == 0)
            mesh.points.emplace_back(0, 0, corner.y);
        else
            for (const auto direction : directions)
                mesh.points.emplace_back(corner.x * direction, corner.y);
    }
    for (std::size_t ring = 1; ring < profile.size(); ++ring)
    {
        if (profile[ring - 1] == profile[ring])
            continue;
        const auto at = [&](std::size_t k, std::uint32_t i)
        { return rings[k] + (profile[k].x == 0 ? 0 : i % count); };
        for (std::uint32_t i = 0; i < count; ++i)
        {
            const auto a = at(ring - 1, i), b = at(ring - 1, i + 1), c = at(ring, i + 1), d = at(ring, i);
            if (a != b)
                mesh.triangles.push_back({a, b, c});
            if (c != d)
                mesh.triangles.push_back({a, c, d});
        }
    }
    return mesh;
}

BodyMesh sweep(std::span<const glm::vec2> contour, std::span<const glm::vec2> profile)
{
    constexpr float smoothTurn = .7f; // The cosine of the turn, about 45 degrees.
    // Where the corners of the contour are and how they move inwards. A sharp one comes twice.
    std::vector<std::pair<glm::vec2, glm::vec2>> columns;
    const auto n = contour.size();
    for (std::size_t i = 0; i < n; ++i)
    {
        const auto before = inwardNormal(contour[(i + n - 1) % n], contour[i]),
                   after = inwardNormal(contour[i], contour[(i + 1) % n]);
        columns.insert(columns.end(), glm::dot(before, after) < smoothTurn ? 2u : 1u,
                       {contour[i], cornerOffset(before, after)});
    }
    BodyMesh mesh;
    for (const auto point : profile)
        for (const auto& [corner, offset] : columns)
            mesh.points.emplace_back(corner + point.x * offset, point.y);
    for (std::size_t ring = 0; ring < profile.size(); ++ring)
    {
        const auto next = (ring + 1) % profile.size();
        if (profile[ring] == profile[next])
            continue;
        for (std::size_t i = 0; i < columns.size(); ++i)
        {
            const auto j = (i + 1) % columns.size();
            if (columns[i].first == columns[j].first)
                continue;
            const auto at = [&](std::size_t row, std::size_t column)
            { return static_cast<std::uint32_t>(row * columns.size() + column); };
            mesh.triangles.push_back({at(ring, i), at(ring, j), at(next, j)});
            mesh.triangles.push_back({at(ring, i), at(next, j), at(next, i)});
        }
    }
    return mesh;
}

bool closedBody(const BodyMesh& mesh)
{
    // Points repeated for a sharp edge are one place.
    using Place = std::tuple<float, float, float>;
    std::map<std::pair<Place, Place>, int> balance;
    const auto place = [&](std::uint32_t i)
    {
        const auto p = mesh.points[i];
        return Place{p.x, p.y, p.z};
    };
    for (const auto& triangle : mesh.triangles)
        for (std::size_t i = 0; i < triangle.size(); ++i)
        {
            const auto from = place(triangle[i]), to = place(triangle[(i + 1) % triangle.size()]);
            if (from == to || ++balance[{from, to}] > 1)
                return false;
        }
    for (const auto& [edge, uses] : balance)
        if (!balance.contains({edge.second, edge.first}))
            return false;
    return !mesh.triangles.empty();
}

float bodyVolume(const BodyMesh& mesh)
{
    float volume = 0;
    for (const auto& [a, b, c] : mesh.triangles)
        volume += glm::dot(mesh.points[a], glm::cross(mesh.points[b], mesh.points[c])) / 6;
    return volume;
}
} // namespace vt

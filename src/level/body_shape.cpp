#include "level/body_shape.h"
#include "level/contour.h"
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <map>
#include <numbers>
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
    struct Column
    {
        glm::vec2 corner, offset;
    };
    std::vector<Column> columns;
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
            if (columns[i].corner == columns[j].corner)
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

double triangleDistanceSquared(glm::dvec3 point, glm::dvec3 a, glm::dvec3 b, glm::dvec3 c)
{
    const auto normal = glm::cross(b - a, c - a);
    const double normalSquared = glm::dot(normal, normal);
    if (normalSquared > 0)
    {
        const double distance = glm::dot(point - a, normal);
        const auto projected = point - normal * (distance / normalSquared);
        const auto side = [&](glm::dvec3 u, glm::dvec3 v)
        { return glm::dot(glm::cross(v - u, projected - u), normal); };
        if (side(a, b) >= 0 && side(b, c) >= 0 && side(c, a) >= 0)
            return distance * distance / normalSquared;
    }
    const auto edgeDistance = [&](glm::dvec3 u, glm::dvec3 v)
    {
        const auto edge = v - u;
        const double length = glm::dot(edge, edge);
        const double t = length > 0 ? std::clamp(glm::dot(point - u, edge) / length, 0.0, 1.0) : 0;
        const auto delta = point - (u + t * edge);
        return glm::dot(delta, delta);
    };
    return std::min({edgeDistance(a, b), edgeDistance(b, c), edgeDistance(c, a)});
}

bool overlapsBody(const BodyMesh& mesh, glm::vec3 center, float radius)
{
    if (mesh.triangles.empty())
        return false;
    auto low = mesh.points.front(), high = low;
    for (const auto point : mesh.points)
    {
        low = glm::min(low, point);
        high = glm::max(high, point);
    }
    if (glm::any(glm::lessThan(center + radius, low)) || glm::any(glm::greaterThan(center - radius, high)))
        return false;

    // The oriented solid angles sum to 4 pi inside a closed body and zero outside.
    // Unlike counting ray hits this also handles shared vertices and edges without special cases.
    double angle = 0;
    const auto p = glm::dvec3(center);
    const double radiusSquared = double(radius) * radius;
    for (const auto& [i, j, k] : mesh.triangles)
    {
        const glm::dvec3 a(mesh.points[i]), b(mesh.points[j]), c(mesh.points[k]);
        if (triangleDistanceSquared(p, a, b, c) < radiusSquared)
            return true;
        const auto u = a - p, v = b - p, w = c - p;
        const double lu = glm::length(u), lv = glm::length(v), lw = glm::length(w);
        const double denominator =
            lu * lv * lw + glm::dot(u, v) * lw + glm::dot(v, w) * lu + glm::dot(w, u) * lv;
        angle += 2 * std::atan2(glm::dot(u, glm::cross(v, w)), denominator);
    }
    return std::abs(angle) > 2 * std::numbers::pi;
}
} // namespace vt

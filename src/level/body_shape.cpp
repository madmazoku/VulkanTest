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

#include "board_visual_geometry.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/mat2x2.hpp>
#include <glm/matrix.hpp>

namespace vt
{

LavaLightGrid::LavaLightGrid(glm::vec2 halfSize, std::span<const HeatSource> sources)
{
    const glm::vec2 tile = 2.f * halfSize / float(side);
    for (int y = 0; y < side; ++y)
        for (int x = 0; x < side; ++x)
        {
            const auto first = disks.size();
            const glm::vec2 low = glm::vec2(x, y) * tile - halfSize;
            for (const auto& source : sources)
            {
                const glm::vec2 center(source.mouth);
                const auto closest = glm::clamp(center, low, low + tile);
                if (glm::distance(closest, center) <= reach * source.radius)
                    disks.emplace_back(center, source.mouth.z - holeBevelDepth, source.radius);
            }
            ranges[y * side + x] = {std::uint32_t(first), std::uint32_t(disks.size() - first)};
        }
}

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
    groups.resize(count.x * count.y, glm::vec4(0));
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
            if (mesh.clearSmoothFloor(root, reach * width, gravelMargin))
                groups[y * count.x + x] = {root, width, float((h & 15u) | ((h >> 16) & 0xfff0u))};
        }
}

BoardDrawing::BoardDrawing(std::shared_ptr<const BoardMesh> source) : mesh(std::move(source)), garden(*mesh)
{
    for (const auto& tri : mesh->triangles())
        ranges[static_cast<size_t>(tri.surface)].count += 3;
    std::array<std::uint32_t, static_cast<size_t>(BoardSurface::Count)> cursor;
    std::uint32_t total = 0;
    for (size_t i = 0; i < ranges.size(); ++i)
    {
        ranges[i].first = cursor[i] = total;
        total += ranges[i].count;
    }
    vertices.resize(total);
    const auto normals = floorShadingNormals(*mesh);
    for (const auto& tri : mesh->triangles())
    {
        const auto surface = tri.surface;
        auto& next = cursor[static_cast<size_t>(surface)];
        for (auto index : tri.vertices)
        {
            const auto point = mesh->vertices()[index];
            auto normal = (surface == BoardSurface::Floor || surface == BoardSurface::Hole ||
                           surface == BoardSurface::InnerWall)
                              ? normals[index]
                              : tri.normal;
            if (surface >= BoardSurface::West && surface <= BoardSurface::North && tri.normal.z > 0 &&
                tri.normal.z < .9999f)
            {
                const int axis = (surface == BoardSurface::West || surface == BoardSurface::East) ? 0 : 1;
                const float inset = std::max(0.f, std::abs(point[axis]) - mesh->halfSize()[axis]);
                const float depth = std::max(0.f, mesh->wallHeight() - point.z);
                const float r = inset + depth + std::sqrt(2 * inset * depth);
                if (r > 0)
                {
                    normal = {0, 0, 1 - depth / r};
                    normal[axis] = (point[axis] > 0 ? -1.f : 1.f) * (1 - inset / r);
                    normal = glm::normalize(normal);
                }
            }
            vertices[next++] = {point, normal, 1, surfaceCoordinates(surface, point)};
        }
    }
    glow.first = total;
    appendLavaGlow(vertices, mesh->holes());
    glow.count = static_cast<std::uint32_t>(vertices.size()) - total;

    // There is no floor at the center. Average the rim once when the terrain changes.
    for (const auto& hole : mesh->holes())
    {
        if (hole.radius <= 0)
            continue;
        float height = 0;
        for (glm::vec2 direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
            height += mesh->floorHeight(hole.center + direction * (hole.radius + .001f));
        heatSources.push_back({glm::vec3(hole.center, height * .25f), hole.radius});
    }
}

float beaconHeight(float available, float progress)
{
    if (available <= 0.f)
        return 0.f;
    const float clearance = glm::mix(.75f, .25f, progress) * std::min(standardBallRadius, available);
    return available - clearance;
}

std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh)
{
    std::vector<glm::vec3> normals(mesh.vertices().size(), glm::vec3(0));
    for (const auto& triangle : mesh.triangles())
    {
        if (triangle.surface != BoardSurface::Floor && triangle.surface != BoardSurface::Hole)
            continue;
        const auto& corners = triangle.vertices;
        for (int i = 0; i < 3; ++i)
        {
            const auto p = mesh.vertices()[corners[i]];
            const auto a = mesh.vertices()[corners[(i + 1) % 3]] - p;
            const auto b = mesh.vertices()[corners[(i + 2) % 3]] - p;
            const float angle = std::atan2(glm::length(glm::cross(a, b)), glm::dot(a, b));
            normals[corners[i]] += angle * triangle.normal;
        }
    }
    for (auto& normal : normals)
        if (glm::dot(normal, normal) > 0)
            normal = glm::normalize(normal);
    const auto walls = mesh.wallNormals();
    const auto first = normals.size() - walls.size();
    for (std::size_t i = 0; i < walls.size(); ++i)
    {
        const auto n = walls[i];
        glm::vec3 normal(n);
        if (n.w > 0)
            normal +=
                n.w * (mesh.floorNormal(glm::vec2(mesh.vertices()[first + i]), normals) - glm::vec3(0, 0, 1));
        normals[first + i] = glm::normalize(normal);
    }
    return normals;
}

namespace
{
// Three edges per hexagon cover the network once. Neighbours share the integer key
// of each junction, so its displacement is identical whichever cell emits the edge.
constexpr float cellUnit = .105f;
constexpr float rowUnit = 1.7320508f * cellUnit;
constexpr glm::ivec2 corners[] = {{2, 0}, {1, 1}, {-1, 1}, {-2, 0}};

glm::vec2 crackJunction(glm::ivec2 key)
{
    auto hash = std::uint32_t(key.x) * 1597334677u ^ std::uint32_t(key.y) * 3812015801u;
    hash = (hash ^ (hash >> 16)) * 2246822519u;
    hash ^= hash >> 13;
    const glm::vec2 jitter = glm::vec2(hash & 65535u, hash >> 16) / 65535.f - .5f;
    return glm::vec2(key) * glm::vec2(cellUnit, rowUnit) + .134f * jitter;
}

void appendCrack(std::vector<BoardVertex>& vertices, glm::vec2 a, glm::vec2 b, const BoardHole& hole)
{
    const auto axis = glm::normalize(b - a);
    const glm::vec2 across(-axis.y, axis.x);
    // Clip the strip's spine to the throat. Opaque depth clips the halo to its actual polygonal wall.
    const float radius = hole.radius * throatScale;
    const float sideways = glm::dot(hole.center - a, across);
    if (std::abs(sideways) >= radius)
        return;
    const float middle = glm::dot(hole.center - a, axis);
    const float halfChord = std::sqrt(radius * radius - sideways * sideways);
    const float begin = std::max(0.f, middle - halfChord);
    const float end = std::min(glm::distance(a, b), middle + halfChord);
    if (begin >= end)
        return;
    const glm::vec2 start = a + begin * axis, finish = a + end * axis;
    constexpr float base = lavaHeight + .002f;
    constexpr float top = base + 1.2f * standardBallRadius;
    constexpr glm::vec3 up{0, 0, 1};
    const auto wing = .058f * across;
    const auto quad = [&](BoardVertex v0, BoardVertex v1, BoardVertex v2, BoardVertex v3)
    { vertices.insert(vertices.end(), {v0, v1, v2, v0, v2, v3}); };
    // materialPoint.x spans the halo width. A negative y selects crust, 0..1 is height in the air.
    quad({{start - wing, base}, up, 1, {-1, -1}}, {{finish - wing, base}, up, 1, {-1, -1}},
         {{finish + wing, base}, up, 1, {1, -1}}, {{start + wing, base}, up, 1, {1, -1}});
    quad({{start, base}, up, 1, {0, 0}}, {{finish, base}, up, 1, {0, 0}}, {{finish, top}, up, 1, {0, 1}},
         {{start, top}, up, 1, {0, 1}});
}
} // namespace

void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const BoardHole> holes)
{
    const glm::vec2 stride(3 * cellUnit, 2 * rowUnit);
    for (const auto& hole : holes)
    {
        if (hole.radius <= 0)
            continue;
        const float radius = hole.radius * throatScale;
        const auto first = glm::ivec2(glm::floor((hole.center - radius) / stride)) - 1;
        const auto last = glm::ivec2(glm::ceil((hole.center + radius) / stride)) + 1;
        for (int x = first.x; x <= last.x; ++x)
            for (int y = first.y; y <= last.y; ++y)
            {
                const glm::ivec2 cell(3 * x, 2 * y + (x & 1));
                auto a = crackJunction(cell + corners[0]);
                for (std::size_t i = 1; i < std::size(corners); ++i)
                {
                    const auto b = crackJunction(cell + corners[i]);
                    appendCrack(vertices, a, b, hole);
                    a = b;
                }
            }
    }
}
} // namespace vt

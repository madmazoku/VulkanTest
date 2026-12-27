#include "level/validate_level.h"
#include "level/altar.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <numbers>
#include <stdexcept>

namespace vt
{
namespace
{
bool validTerrain(const TerrainSettings& terrain)
{
    return terrain.relief >= 0 && terrain.relief <= TerrainSettings::maxRelief &&
           terrain.scale >= TerrainSettings::minScale && terrain.scale <= TerrainSettings::maxScale;
}

bool finite(glm::vec2 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y);
}

bool overlapsHole(const LevelLayout& level, glm::vec2 center, float margin)
{
    return std::any_of(
        level.holes.begin(), level.holes.end(), [center, margin](const BoardHole& hole)
        { return hole.radius > 0 && glm::distance(hole.center, center) < hole.radius + margin; });
}

// Every wall must leave room around the objects and holes for its rounded foot.
void validateWalls(const LevelDefinition& level, const MazeLayout& maze)
{
    const auto finiteSegment = [](const MazeSegment& s) { return finite(s.a) && finite(s.b); };
    if (!std::all_of(maze.passages.begin(), maze.passages.end(), finiteSegment))
        throw std::invalid_argument("Invalid maze passage coordinates");
    for (const auto& axis : maze.axes)
    {
        if (!finiteSegment(axis))
            throw std::invalid_argument("Invalid maze wall coordinates");
        const auto blocked = [&](glm::vec2 center, float radius)
        { return distanceTo(center, axis) < radius + MazeLayout::halfWidth + MazeLayout::fillet; };
        for (const auto& object : level.objects)
            if (blocked(object->seat().center, object->seat().socketRadius()))
                throw std::invalid_argument("A maze wall overlaps an object");
        for (const auto& hole : level.holes)
            if (hole.radius > 0 && blocked(hole.center, hole.radius))
                throw std::invalid_argument("A maze wall overlaps a hole");
        const auto start = startPlace(level);
        if (blocked(start.center, std::max(start.radius, ballRadius)))
            throw std::invalid_argument("A maze wall overlaps the start");
    }
}

// The floor is cut along the socket of every object, so sockets need free floor around them.
void validateObjects(const LevelLayout& level)
{
    for (std::size_t i = 0; i < level.objects.size(); ++i)
    {
        const auto& object = *level.objects[i];
        const auto& seat = object.seat();
        if (!finite(seat.center) || !std::isfinite(object.outerRadius()) || object.outerRadius() <= 0)
            throw std::invalid_argument("Invalid board object");
        if (static_cast<std::size_t>(seat.centerMaterial) >= level.materials.size())
            throw std::invalid_argument("An object uses an unknown material");
        const float radius = seat.socketRadius();
        if (radius <= 0)
            continue; // It leaves the floor alone.
        if (glm::any(glm::greaterThanEqual(glm::abs(seat.center) + radius, level.halfSize)))
            throw std::invalid_argument("An object does not fit inside the frame");
        if (overlapsHole(level, seat.center, radius))
            throw std::invalid_argument("An object overlaps a hole");
        for (std::size_t j = 0; j < i; ++j)
        {
            const auto& other = level.objects[j]->seat();
            if (other.radius > 0 && glm::distance(seat.center, other.center) < radius + other.socketRadius())
                throw std::invalid_argument("Objects overlap");
        }
    }
}
} // namespace

void validateLevel(const LevelDefinition& level)
{
    const bool valid = finite(level.halfSize) && finite(level.spawn) && level.ball.mass > 0 &&
                       std::isfinite(level.ball.mass) && level.ball.inertiaRatio > 0 &&
                       std::isfinite(level.ball.inertiaRatio) && level.halfSize.x > ballRadius &&
                       level.halfSize.y > ballRadius && level.wallHeight > ballRadius &&
                       std::isfinite(level.wallHeight);
    const auto validMaterial = [](const ContactMaterial& m)
    {
        return std::isfinite(m.staticFriction) && std::isfinite(m.slidingFriction) &&
               m.slidingFriction >= 0 && m.staticFriction >= m.slidingFriction &&
               std::isfinite(m.rollingResistance) && m.rollingResistance >= 0 && m.restitution >= 0 &&
               m.restitution <= 1;
    };
    if (!valid || !validTerrain(level.terrain) || !validMaterial(level.ball.material) ||
        level.materials.size() <= static_cast<std::size_t>(BoardMaterial::Cup) ||
        level.materials.size() > 256 /* BoardMaterial is one byte. */ ||
        !std::all_of(level.materials.begin(), level.materials.end(), [&](const SurfaceMaterial& m)
                     { return validMaterial(m.contact) && m.grain >= 0 && m.grain <= 1; }))
        throw std::invalid_argument("Invalid board level definition");
    for (const auto& hole : level.holes)
    {
        if (!std::isfinite(hole.radius) || hole.radius < 0 || !finite(hole.center) ||
            (hole.radius > 0 &&
             glm::any(glm::greaterThanEqual(glm::abs(hole.center) + hole.radius, level.halfSize))))
            throw std::invalid_argument("Invalid board hole");
        // The throat is an inscribed polygon. The ball must clear its faces, not just its vertices.
        constexpr float clearance = .0001f;
        const float throatApothem =
            hole.radius * throatScale * std::cos(std::numbers::pi_v<float> / (2 * holeCircleHalfSegments));
        if (hole.radius > 0 && ballRadius + clearance >= throatApothem)
            throw std::invalid_argument("A hole is too narrow for the ball.");
    }
    for (std::size_t i = 0; i < level.holes.size(); ++i)
    {
        const auto& hole = level.holes[i];
        for (std::size_t j = i + 1; j < level.holes.size(); ++j)
        {
            const auto& other = level.holes[j];
            if (hole.radius > 0 && other.radius > 0 &&
                glm::distance(hole.center, other.center) < hole.radius + other.radius)
                throw std::invalid_argument("Board holes overlap");
        }
    }
    for (const auto& region : level.materialRegions)
        if (static_cast<std::size_t>(region.material) >= level.materials.size() ||
            std::any_of(
                region.contours.begin(), region.contours.end(), [](const auto& contour)
                { return contour.size() < 3 || !std::all_of(contour.begin(), contour.end(), finite); }))
            throw std::invalid_argument("Invalid board material region");
}

void validatePlacement(const LevelDefinition& level)
{
    validateObjects(level);
    if (overlapsHole(level, startPlace(level).center, ballRadius))
        throw std::invalid_argument("The start overlaps a hole");
    if (level.maze)
        validateWalls(level, *level.maze);
}
} // namespace vt

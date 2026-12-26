#include "level/validate_level.h"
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
    return terrain.relief >= 0 && terrain.relief <= 2 && terrain.scale >= TerrainSettings::minScale &&
           terrain.scale <= TerrainSettings::maxScale;
}

bool overlapsHole(const LevelDefinition& level, glm::vec2 center, float margin)
{
    return std::any_of(
        level.holes.begin(), level.holes.end(), [center, margin](const BoardHole& hole)
        { return hole.radius > 0 && glm::distance(hole.center, center) < hole.radius + margin; });
}

// Every wall must leave room around the pads and holes for its rounded foot.
void validateWalls(const LevelDefinition& level, const MazeLayout& maze)
{
    const auto validPoint = [](glm::vec2 p) { return std::isfinite(p.x) && std::isfinite(p.y); };
    const auto finiteSegment = [&](const MazeSegment& s) { return validPoint(s.a) && validPoint(s.b); };
    if (!std::all_of(maze.passages.begin(), maze.passages.end(), finiteSegment))
        throw std::invalid_argument("Invalid maze passage coordinates");
    for (const auto& axis : maze.axes)
    {
        if (!finiteSegment(axis))
            throw std::invalid_argument("Invalid maze wall coordinates");
        const auto blocked = [&](glm::vec2 center, float radius)
        { return distanceTo(center, axis) < radius + MazeLayout::halfWidth + MazeLayout::fillet; };
        if (blocked(level.start, std::max(level.startRadius, level.ball.radius)) ||
            blocked(level.goal, std::max(level.goalRadius, level.ball.radius)))
            throw std::invalid_argument("A maze wall overlaps the start or goal");
        for (const auto& pad : level.checkpoints)
            if (pad.radius > 0 && blocked(pad.center, std::max(pad.radius, level.ball.radius)))
                throw std::invalid_argument("A maze wall overlaps a checkpoint");
        for (const auto& hole : level.holes)
            if (hole.radius > 0 && blocked(hole.center, hole.radius))
                throw std::invalid_argument("A maze wall overlaps a hole");
    }
}
} // namespace

void validateLevel(const LevelDefinition& level)
{
    const auto finite = [](glm::vec2 v) { return std::isfinite(v.x) && std::isfinite(v.y); };
    const bool valid =
        finite(level.halfSize) && finite(level.start) && finite(level.goal) && level.ball.radius > 0 &&
        std::isfinite(level.ball.radius) && level.ball.mass > 0 && std::isfinite(level.ball.mass) &&
        level.ball.inertiaRatio > 0 && std::isfinite(level.ball.inertiaRatio) &&
        level.halfSize.x > level.ball.radius && level.halfSize.y > level.ball.radius &&
        level.wallHeight > 0 && std::isfinite(level.wallHeight) && level.startRadius > 0 &&
        std::isfinite(level.startRadius) && level.goalRadius > 0 && std::isfinite(level.goalRadius);
    const auto validMaterial = [](const ContactMaterial& m)
    {
        return std::isfinite(m.staticFriction) && std::isfinite(m.slidingFriction) &&
               m.slidingFriction >= 0 && m.staticFriction >= m.slidingFriction &&
               std::isfinite(m.rollingResistance) && m.rollingResistance >= 0 && m.restitution >= 0 &&
               m.restitution <= 1;
    };
    if (!valid || !validTerrain(level.terrain) ||
        !(level.startHeight >= 0 && std::isfinite(level.startHeight)) ||
        !(level.goalDepth >= 0 && std::isfinite(level.goalDepth)) || !validMaterial(level.ball.material) ||
        !std::all_of(level.surfaces.begin(), level.surfaces.end(), validMaterial))
        throw std::invalid_argument("Invalid board level definition");
    if (glm::any(glm::greaterThanEqual(glm::abs(level.goal) + level.goalRadius, level.halfSize)))
        throw std::invalid_argument("Invalid board goal");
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
        if (hole.radius > 0 && level.ball.radius + clearance >= throatApothem)
            throw std::invalid_argument("Ball radius is too large to pass through a hole.");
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
        if (!finite(region.center) || !std::isfinite(region.radius) || region.radius < 0 ||
            region.surface >= BoardSurface::Count || region.material > BoardMaterial::Cup)
            throw std::invalid_argument("Invalid board material region");

    for (std::size_t i = 0; i < level.checkpoints.size(); ++i)
    {
        const auto& checkpoint = level.checkpoints[i];
        const float margin = std::max(checkpoint.radius, level.ball.radius);
        if (!std::isfinite(checkpoint.radius) || checkpoint.radius < 0 || !finite(checkpoint.center) ||
            (checkpoint.radius > 0 &&
             (glm::any(glm::greaterThanEqual(glm::abs(checkpoint.center) + margin, level.halfSize)) ||
              overlapsHole(level, checkpoint.center, margin) ||
              glm::distance(checkpoint.center, level.goal) < checkpoint.radius + level.goalRadius)))
            throw std::invalid_argument("Invalid board checkpoint");
        if (checkpoint.radius <= 0)
            continue;
        for (std::size_t j = i + 1; j < level.checkpoints.size(); ++j)
        {
            const auto& other = level.checkpoints[j];
            if (other.radius > 0 &&
                glm::distance(checkpoint.center, other.center) < checkpoint.radius + other.radius)
                throw std::invalid_argument("Checkpoints overlap");
        }
    }
}

void validatePlacement(const LevelDefinition& level)
{
    const float startMargin =
        level.startHeight > 0 ? std::max(level.startRadius, level.ball.radius) : level.ball.radius;
    if (overlapsHole(level, level.start, startMargin) || overlapsHole(level, level.goal, level.goalRadius))
        throw std::invalid_argument("Start or goal overlaps a hole");
    if (level.maze)
        validateWalls(level, *level.maze);
}
} // namespace vt

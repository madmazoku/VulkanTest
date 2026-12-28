#include "level/validate_level.h"
#include "level/altar.h"
#include "level/board_error.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <numbers>
#include <string>

namespace vt
{
namespace
{
bool finite(glm::vec2 v)
{
    return std::isfinite(v.x) && std::isfinite(v.y);
}

bool within(float value, float low, float high)
{
    return value >= low && value <= high;
}

void require(bool valid, const std::string& problem)
{
    if (!valid)
        throw BoardError(problem);
}

// Items are numbered by their places in the lists of the layout, from zero.
std::string numbered(const char* item, std::size_t place)
{
    return item + (' ' + std::to_string(place));
}

void validateContact(const ContactMaterial& contact, const std::string& owner)
{
    require(std::isfinite(contact.staticFriction) && contact.slidingFriction >= 0 &&
                contact.staticFriction >= contact.slidingFriction,
            owner + ": sliding friction must be between zero and static friction");
    require(std::isfinite(contact.rollingResistance) && contact.rollingResistance >= 0,
            owner + ": rolling resistance must not be negative");
    require(within(contact.restitution, 0, 1), owner + ": restitution must be between 0 and 1");
}

void validateTerrain(const TerrainSettings& terrain)
{
    require(within(terrain.relief, 0, TerrainSettings::maxRelief), "The terrain relief is out of range");
    require(within(terrain.scale, TerrainSettings::minScale, TerrainSettings::maxScale),
            "The size of the terrain features is out of range");
}

void validateMaterials(const SurfaceMaterials& materials)
{
    require(materials.size() > static_cast<std::size_t>(BoardMaterial::Cup),
            "The board lacks some of the built-in materials");
    require(materials.size() <= 256, "The board has more than 256 materials"); // BoardMaterial is one byte.
    for (std::size_t i = 0; i < materials.size(); ++i)
    {
        const auto& material = materials[i];
        const auto name = numbered("Material", i);
        validateContact(material.contact, name);
        require(within(material.grain, 0, 1), name + ": grain must be between 0 and 1");
        require(within(material.coarseness, 0, 1), name + ": coarseness must be between 0 and 1");
        for (int channel = 0; channel < 3; ++channel)
            require(within(material.color[channel], 0, 1), name + ": color must be between 0 and 1");
    }
}

void validateHoles(const LevelLayout& level)
{
    // The throat is an inscribed polygon. The ball must clear its faces, not just its vertices.
    constexpr float clearance = .0001f;
    const float apothem = throatScale * std::cos(std::numbers::pi_v<float> / (2 * holeCircleHalfSegments));
    for (std::size_t i = 0; i < level.holes.size(); ++i)
    {
        const auto& hole = level.holes[i];
        const auto name = numbered("Hole", i);
        require(finite(hole.center) && std::isfinite(hole.radius) && hole.radius > 0,
                name + " needs a position and a positive radius");
        require(glm::all(glm::lessThan(glm::abs(hole.center) + hole.radius, level.halfSize)),
                name + " does not fit inside the frame");
        require(hole.radius * apothem > ballRadius + clearance, name + " is too narrow for the ball");
        for (std::size_t j = 0; j < i; ++j)
            require(glm::distance(hole.center, level.holes[j].center) >= hole.radius + level.holes[j].radius,
                    name + " overlaps hole " + std::to_string(j));
    }
}

void validateRegions(const LevelLayout& level)
{
    for (std::size_t i = 0; i < level.materialRegions.size(); ++i)
    {
        const auto& region = level.materialRegions[i];
        const auto name = numbered("Material region", i);
        require(static_cast<std::size_t>(region.material) < level.materials.size(),
                name + " uses an unknown material");
        for (const auto& contour : region.contours)
            require(contour.size() >= 3 && std::all_of(contour.begin(), contour.end(), finite),
                    name + " has a contour without three valid corners");
    }
}

bool overlapsHole(const LevelLayout& level, glm::vec2 center, float margin)
{
    return std::any_of(level.holes.begin(), level.holes.end(), [center, margin](const BoardHole& hole)
                       { return glm::distance(hole.center, center) < hole.radius + margin; });
}

// A capsule is a closed segment with a rounded margin. A degenerate segment is a disk.
struct FootprintPart
{
    MazeSegment axis;
    float radius;
};

std::vector<FootprintPart> footprint(const BoardObject& object)
{
    const auto& seat = object.seat();
    if (seat.radius == 0)
        return {}; // A wall-mounted object may overlap the wall it is attached to.
    float tip = 0, width = 0;
    if (dynamic_cast<const StartAltar*>(&object))
    {
        tip = gpu::startArrowTip;
        width = gpu::startArrowHalfWidth;
    }
    else if (dynamic_cast<const GoalAltar*>(&object))
    {
        tip = gpu::goalArrowTip;
        width = gpu::goalArrowHalfWidth;
    }
    else if (dynamic_cast<const CheckpointAltar*>(&object))
    {
        tip = gpu::checkpointArrowTip;
        width = gpu::checkpointArrowHalfWidth;
    }
    const float base = tip > 0 ? seat.socketRadius() : std::max(seat.socketRadius(), object.outerRadius());
    std::vector<FootprintPart> parts{{{seat.center, seat.center}, base}};
    // Conservative rounded bounds for the four arrows. The disk covers their inner ends.
    if (tip > 0)
        for (const auto direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
            parts.push_back({{seat.center, seat.center + direction * ((tip - width) * seat.radius)},
                             width * seat.radius});
    return parts;
}

bool overlaps(const FootprintPart& a, const FootprintPart& b)
{
    return distanceTo(a.axis, b.axis) < a.radius + b.radius;
}

// Every wall must leave room around the objects and holes for its rounded foot.
void validateWalls(const LevelLayout& level, const MazeLayout& maze)
{
    std::vector<FootprintPart> occupied;
    for (const auto& object : level.objects)
    {
        const auto parts = footprint(*object);
        occupied.insert(occupied.end(), parts.begin(), parts.end());
    }
    const auto finiteSegment = [](const MazeSegment& s) { return finite(s.a) && finite(s.b); };
    if (!std::all_of(maze.passages.begin(), maze.passages.end(), finiteSegment))
        throw BoardError("Invalid maze passage coordinates");
    for (const auto& axis : maze.axes)
    {
        if (!finiteSegment(axis))
            throw BoardError("Invalid maze wall coordinates");
        const auto blocked = [&](glm::vec2 center, float radius)
        { return distanceTo(center, axis) < radius + MazeLayout::halfWidth + MazeLayout::fillet; };
        const FootprintPart wall{axis, MazeLayout::halfWidth + MazeLayout::fillet};
        for (const auto& part : occupied)
            if (overlaps(wall, part))
                throw BoardError("A maze wall overlaps an object");
        for (const auto& hole : level.holes)
            if (blocked(hole.center, hole.radius))
                throw BoardError("A maze wall overlaps a hole");
        const auto start = startPlace(level);
        if (blocked(start.center, std::max(start.radius, ballRadius)))
            throw BoardError("A maze wall overlaps the start");
    }
}

// The floor is cut along the socket of every object, so sockets need free floor around them.
void validateObjects(const LevelLayout& level)
{
    if (indicesOf<StartAltar>(level.objects).size() > 1)
        throw BoardError("The board has more than one start altar");
    if (indicesOf<GoalAltar>(level.objects).size() > 1)
        throw BoardError("The board has more than one goal altar");
    if (indicesOf<CheckpointAltar>(level.objects).size() > gpu::altarSiteCount - gpu::firstCheckpointSite)
        throw BoardError("Too many checkpoints to draw");
    std::vector<FootprintPart> occupied;
    for (std::size_t i = 0; i < level.objects.size(); ++i)
    {
        require(bool(level.objects[i]), numbered("Object", i) + " is missing");
        const auto& object = *level.objects[i];
        const auto& seat = object.seat();
        if (const auto rule = object.holdRule())
        {
            require(rule->ticks > 0, numbered("Object", i) + " needs a positive hold duration");
            require(finite(rule->zone.center) && std::isfinite(rule->zone.radius) && rule->zone.radius >= 0 &&
                        rule->zone.maxSpeed >= 0,
                    numbered("Object", i) + " has an invalid hold zone");
        }
        if (!finite(seat.center) || !std::isfinite(object.outerRadius()) || object.outerRadius() <= 0)
            throw BoardError("Invalid board object");
        if (static_cast<std::size_t>(seat.centerMaterial) >= level.materials.size())
            throw BoardError("An object uses an unknown material");
        const auto parts = footprint(object);
        for (const auto& part : parts)
        {
            const auto extent = glm::max(glm::abs(part.axis.a), glm::abs(part.axis.b)) + part.radius;
            if (glm::any(glm::greaterThanEqual(extent, level.halfSize)))
                throw BoardError("An object does not fit inside the frame");
            for (const auto& hole : level.holes)
                if (overlaps(part, {{hole.center, hole.center}, hole.radius}))
                    throw BoardError("An object overlaps a hole");
            for (const auto& other : occupied)
                if (overlaps(part, other))
                    throw BoardError("Objects overlap");
        }
        occupied.insert(occupied.end(), parts.begin(), parts.end());
    }
}
} // namespace

void validateLevel(const LevelDefinition& level)
{
    const auto& layout = level.layout;
    const auto& physics = level.physics;
    require(finite(layout.halfSize) && layout.halfSize.x > ballRadius && layout.halfSize.y > ballRadius,
            "The board is smaller than the ball");
    require(finite(layout.spawn), "The start has no valid position");
    require(std::isfinite(layout.wallHeight) && layout.wallHeight > ballRadius,
            "The walls are lower than the radius of the ball");
    require(std::isfinite(physics.ball.mass) && physics.ball.mass > 0,
            "The mass of the ball must be positive");
    require(std::isfinite(physics.ball.inertiaRatio) && physics.ball.inertiaRatio > 0,
            "The inertia of the ball must be positive");
    validateContact(physics.ball.material, "The ball");
    validateTerrain(physics.terrain);
    validateMaterials(layout.materials);
    validateHoles(layout);
    validateRegions(layout);
}

void validatePlacement(const LevelDefinition& level)
{
    const auto& layout = level.layout;
    validateObjects(layout);
    if (overlapsHole(layout, startPlace(layout).center, ballRadius))
        throw BoardError("The start overlaps a hole");
    if (layout.maze)
        validateWalls(layout, *layout.maze);
}
} // namespace vt

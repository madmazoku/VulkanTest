#include "level/validate_level.h"
#include "level/altar.h"
#include "level/board_error.h"
#include "shared/board_constants.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <numbers>
#include <span>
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
    require(materials.size() >= defaultMaterials().size(), "The board lacks some of the built-in materials");
    require(materials.size() <= gpu::materialCapacity,
            "The board has more than " + std::to_string(gpu::materialCapacity) + " materials");
    for (std::size_t i = 0; i < materials.size(); ++i)
    {
        const auto& material = materials[i];
        const auto name = numbered("Material", i);
        validateContact(material.contact, name);
        require(material.cover == FloorCover::Plain || material.cover == FloorCover::Lawn ||
                    material.cover == FloorCover::Gravel,
                name + ": unknown floor cover");
        require(material.solidFinish == SolidFinish::Plain || material.solidFinish == SolidFinish::Masonry,
                name + ": unknown solid finish");
        require(within(material.grain, 0, 1), name + ": grain must be between 0 and 1");
        require(within(material.coarseness, 0, 1), name + ": coarseness must be between 0 and 1");
        for (int channel = 0; channel < 3; ++channel)
            require(within(material.color[channel], 0, 1), name + ": color must be between 0 and 1");
    }
}

// The floor from the centre to the rounded foot of the frame.
glm::vec2 openHalfSize(const LevelLayout& level)
{
    return level.halfSize - MazeLayout::fillet;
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
        require(glm::all(glm::lessThan(glm::abs(hole.center) + hole.radius, openHalfSize(level))),
                name + " does not fit inside the frame");
        require(hole.radius * apothem > ballRadius + clearance, name + " is too narrow for the ball");
        for (std::size_t j = 0; j < i; ++j)
            require(glm::distance(hole.center, level.holes[j].center) >= hole.radius + level.holes[j].radius,
                    name + numbered(" overlaps hole", j));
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

struct OccupiedFloor
{
    FloorArea area;
    std::size_t object;
};

// Every wall must leave room around the objects and holes for its rounded foot.
void validateWalls(const LevelLayout& level, const MazeLayout& maze)
{
    std::vector<OccupiedFloor> occupied;
    for (std::size_t i = 0; i < level.objects.size(); ++i)
        for (const auto& area : level.objects[i]->footprint())
            occupied.push_back({area, i});
    const auto finiteSegment = [](const Segment2& s) { return finite(s.a) && finite(s.b); };
    for (std::size_t i = 0; i < maze.passages.size(); ++i)
        if (!finiteSegment(maze.passages[i]))
            throw BoardError(numbered("Maze passage", i) + " has invalid coordinates");
    for (std::size_t i = 0; i < maze.axes.size(); ++i)
    {
        const auto& axis = maze.axes[i];
        if (!finiteSegment(axis))
            throw BoardError(numbered("Maze wall", i) + " has invalid coordinates");
        const auto blocked = [&](glm::vec2 center, float radius)
        { return distanceTo(center, axis) < radius + MazeLayout::halfWidth + MazeLayout::fillet; };
        const FloorArea wall{axis, MazeLayout::halfWidth + MazeLayout::fillet};
        for (const auto& [area, object] : occupied)
            if (wall.overlaps(area))
                throw BoardError(numbered("Maze wall", i) + numbered(" overlaps object", object));
        for (std::size_t j = 0; j < level.holes.size(); ++j)
            if (blocked(level.holes[j].center, level.holes[j].radius))
                throw BoardError(numbered("Maze wall", i) + numbered(" overlaps hole", j));
        const auto start = startPlace(level);
        if (blocked(start.center, std::max(start.radius, ballRadius)))
            throw BoardError(numbered("Maze wall", i) + " overlaps the start");
    }
}

void validateAltarCounts(const BoardObjects& objects)
{
    const auto altars = objectsOf<Altar>(objects);
    const auto count = [&](AltarKind kind)
    {
        return std::count_if(altars.begin(), altars.end(),
                             [kind](const Altar* altar) { return altar->kind() == kind; });
    };
    require(count(AltarKind::Start) <= 1, "The board has more than one start altar");
    require(count(AltarKind::Goal) <= 1, "The board has more than one goal altar");
    require(count(AltarKind::Checkpoint) <= gpu::altarSiteCount - gpu::firstCheckpointSite,
            "Too many checkpoints to draw");
}

bool validArea(const FloorArea& area)
{
    return finite(area.axis.a) && finite(area.axis.b) && std::isfinite(area.radius) && area.radius >= 0;
}

void validateHold(const HoldRule& rule, const std::string& name)
{
    require(rule.ticks > 0, name + " needs a positive hold duration");
    require(validArea(rule.zone.area) && rule.zone.maxSpeed >= 0, name + " has an invalid hold zone");
}

void validateSeat(const FloorSeat& seat, const TerrainSettings& terrain, const std::string& name)
{
    require(finite(seat.center) && std::isfinite(seat.radius) && seat.radius >= 0 &&
                std::isfinite(seat.rim) && seat.rim >= 1.f,
            name + " needs a position and a positive size");
    if (!seat.shape)
        return;
    const auto heights = seat.shape->heights();
    require(std::isfinite(heights.low) && std::isfinite(heights.high) && heights.low <= heights.high,
            name + " has invalid shape heights");
    // A floor deep enough to cross the lava plane would kill the ball while still supported.
    const float lowest = seat.rise() - terrain.amplitude() + heights.low;
    require(lowest > lavaHeight + ballRadius, name + " reaches into the lava");
    float previousRing = 0;
    for (float ring : seat.shape->rings())
    {
        require(ring > previousRing && ring <= seat.rim, name + " has invalid shape rings");
        previousRing = ring;
    }
}

void validateParts(std::span<const ObjectPart> parts, const SurfaceMaterials& materials,
                   const std::string& name)
{
    for (const auto& part : parts)
    {
        require(validArea(part.area), name + " has an invalid floor part");
        require(static_cast<std::size_t>(part.material) < materials.size(),
                name + " uses an unknown material");
    }
}

// The floor is cut along the socket of an object, so it needs free floor around it.
void validateFootprint(const LevelLayout& level, std::span<const FloorArea> footprint,
                       std::span<const OccupiedFloor> occupied, const std::string& name)
{
    for (const auto& area : footprint)
    {
        require(validArea(area), name + " has an invalid footprint");
        const auto extent = glm::max(glm::abs(area.axis.a), glm::abs(area.axis.b)) + area.radius;
        require(glm::all(glm::lessThan(extent, openHalfSize(level))),
                name + " does not fit inside the frame");
        for (std::size_t j = 0; j < level.holes.size(); ++j)
            if (area.overlaps(FloorArea::disc(level.holes[j].center, level.holes[j].radius)))
                throw BoardError(name + numbered(" overlaps hole", j));
        for (const auto& [other, owner] : occupied)
            if (area.overlaps(other))
                throw BoardError(name + numbered(" overlaps object", owner));
    }
}

void validateObjects(const LevelLayout& level, const TerrainSettings& terrain)
{
    validateAltarCounts(level.objects);
    std::vector<OccupiedFloor> occupied;
    for (std::size_t i = 0; i < level.objects.size(); ++i)
    {
        const auto name = numbered("Object", i);
        require(bool(level.objects[i]), name + " is missing");
        const auto& object = *level.objects[i];
        if (const auto rule = object.holdRule())
            validateHold(*rule, name);
        validateSeat(object.seat(), terrain, name);
        require(std::isfinite(object.outerRadius()) && object.outerRadius() >= 0,
                name + " needs a position and a positive size");
        validateParts(object.parts(), level.materials, name);
        validateFootprint(level, object.footprint(), occupied, name);
        for (const auto& area : object.footprint())
            occupied.push_back({area, i});
    }
}
} // namespace

void validateLevel(const LevelDefinition& level)
{
    const auto& layout = level.layout;
    const auto& physics = level.physics;
    const auto open = openHalfSize(layout);
    require(finite(layout.halfSize) && open.x > ballRadius && open.y > ballRadius,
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
    for (const auto surface : {BoardSurface::Frame, BoardSurface::InnerWall, BoardSurface::WallTop,
                               BoardSurface::Hole, BoardSurface::Lava})
        require(static_cast<std::size_t>(layout.solidMaterials.forSurface(surface)) < layout.materials.size(),
                "A solid surface uses an unknown material");
    validateHoles(layout);
    validateRegions(layout);
}

void validatePlacement(const LevelDefinition& level)
{
    const auto& layout = level.layout;
    validateObjects(layout, level.physics.terrain);
    const auto start = startPlace(layout);
    require(glm::all(glm::lessThan(glm::abs(start.center) + ballRadius, openHalfSize(layout))),
            "The start does not fit inside the frame");
    if (overlapsHole(layout, start.center, ballRadius))
        throw BoardError("The start overlaps a hole");
    if (layout.maze)
        validateWalls(layout, *layout.maze);
}
} // namespace vt

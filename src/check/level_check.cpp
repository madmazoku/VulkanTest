#include "check/level_check.h"
#include "level/altar.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include "level/board_error.h"
#include "level/pit.h"
#include "shared/board_constants.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <span>
#include <string>
#include <vector>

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
        require(material.level == SurfaceLevel::Pit || material.level == SurfaceLevel::Floor ||
                    material.level == SurfaceLevel::Wall,
                name + ": unknown level");
        require(
            material.solidFinish == SolidFinish::Plain || material.solidFinish == SolidFinish::Fieldstone ||
                material.solidFinish == SolidFinish::Granite || material.solidFinish == SolidFinish::Basalt,
            name + ": unknown solid finish");
        require(!material.molten || (material.fill && material.level == SurfaceLevel::Pit),
                name + ": only a surface in a pit can be lava");
        require(within(material.grain, 0, 1), name + ": grain must be between 0 and 1");
        require(within(material.coarseness, 0, 1), name + ": coarseness must be between 0 and 1");
        for (int channel = 0; channel < 3; ++channel)
            require(within(material.color[channel], 0, 1), name + ": color must be between 0 and 1");
    }
}

// The floor from the centre to the rounded foot of the frame.
glm::vec2 openHalfSize(const LevelLayout& level)
{
    return level.halfSize - wallFillet;
}

void validateAreas(const LevelLayout& level)
{
    for (std::size_t i = 0; i < level.areas.size(); ++i)
    {
        const auto& area = level.areas[i];
        const auto name = numbered("Area", i);
        require(static_cast<std::size_t>(area.material) < level.materials.size(),
                name + " uses an unknown material");
        for (const auto& contour : area.contours)
            require(contour.size() >= 3 && std::all_of(contour.begin(), contour.end(), finite),
                    name + " has a contour without three valid corners");
    }
}

// Every level has a band of heights of its own, so the ball cannot climb from one to the next.
void validateFillHeights(const LevelLayout& level, const TerrainSettings& terrain)
{
    constexpr float ballHeight = 2 * ballRadius;
    constexpr float hopReach = 2.5f * ballRadius; // Of the centre above the floor, see BoardSimulation.
    for (std::size_t i = 0; i < level.materials.size(); ++i)
    {
        const auto& material = level.materials[i];
        const auto name = numbered("Material", i);
        require(material.fill || material.level != SurfaceLevel::Pit,
                name + " has nothing to fill a pit with");
        if (!material.fill)
            continue;
        const auto range = material.fill->heights();
        require(std::isfinite(range.low) && std::isfinite(range.high) && range.low <= range.high,
                name + " has invalid heights");
        const float height = levelHeight(level, material.level);
        const float low = height + range.low, high = height + range.high; // Above the terrain.
        switch (material.level)
        {
        case SurfaceLevel::Pit:
            require(high < -2 * ballHeight, name + " rises too close to the floor for a pit");
            break;
        case SurfaceLevel::Floor:
            require(low - terrain.amplitude() > lavaHeight + ballRadius, name + " reaches into the lava");
            require(high + terrain.amplitude() <= level.wallHeight - hopReach,
                    name + " rises too close to the wall tops for a floor");
            break;
        case SurfaceLevel::Wall:
            require(low > 2 * ballHeight, name + " is too low for a wall");
            break;
        }
    }
}

// Pushes a disc away from the side it overlaps most. Between two corners it settles in many small steps.
bool slidesFree(std::span<const glm::vec2> outline, glm::vec2 p, float radius, float tolerance)
{
    constexpr int pushes = 64;
    for (int i = 0; i <= pushes; ++i)
    {
        if (!contourContains(outline, p))
            return false;
        const auto nearest = nearestOnContour(outline, p);
        const float distance = glm::distance(p, nearest);
        if (distance >= radius - tolerance)
            return true;
        if (distance <= 0)
            return false;
        p += (radius - distance) / distance * (p - nearest);
    }
    return false;
}

// From the edge of a pit to its upright walls.
float shaftInset(const Pit& pit)
{
    return pit.fill->roundsEdge() ? throatInset : 0.f;
}

// The same for a ball between the walls that stand over a pit and what is left of its shaft. A wall meets
// the edge at a sharp corner, which the ball leaves in many small steps.
bool slidesFreeOfWalls(const Pit& pit, std::span<const AreaOutline> walls, glm::vec2 p)
{
    constexpr int pushes = 64;
    constexpr float tolerance = .0001f;
    for (int i = 0; i <= pushes; ++i)
    {
        float overlap = tolerance;
        glm::vec2 push(0);
        const auto keep = [&](const AreaOutline& outline, float distance, bool within)
        {
            const auto nearest = nearestOnContour(outline.outline, p);
            const float away = glm::distance(p, nearest);
            const bool right = outline.contains(p) == within; // The side where the ball belongs.
            const float missing = distance + (right ? -away : away);
            if (missing <= overlap || away <= 0)
                return;
            overlap = missing;
            push = missing / away * (right ? p - nearest : nearest - p);
        };
        keep(pit, shaftInset(pit) + ballRadius, true);
        for (const auto& wall : walls)
            keep(wall, ballRadius, false);
        if (push == glm::vec2(0))
            return true;
        p += push;
    }
    return false;
}

bool ballFitsBeside(const AreaOutline& wall, const Pit& pit, std::span<const AreaOutline> walls)
{
    constexpr float spacing = .3f; // Between the tested points of a long side.
    for (std::size_t i = 0; i < wall.outline.size(); ++i)
    {
        const auto a = wall.outline[i], b = wall.outline[(i + 1) % wall.outline.size()];
        const int count = std::max(1, int(std::ceil(glm::distance(a, b) / spacing)));
        for (int k = 0; k < count; ++k)
        {
            const auto p = glm::mix(a, b, (float(k) + .5f) / float(count));
            const bool overShaft =
                pit.contains(p) && glm::distance(p, nearestOnContour(pit.outline, p)) > shaftInset(pit);
            if (overShaft && !slidesFreeOfWalls(pit, walls, p - ballRadius * inwardNormal(a, b)))
                return false;
        }
    }
    return true;
}

void validatePits(const LevelLayout& level, std::span<const Pit> pits)
{
    const auto open = openHalfSize(level);
    auto walls = outlinesOf(level, SurfaceLevel::Wall);
    std::erase_if(walls, [](const AreaOutline& wall) { return wall.fill != nullptr; });
    for (std::size_t i = 0; i < pits.size(); ++i)
    {
        const auto& pit = pits[i];
        const auto name = numbered("Area", pit.area);
        require(pit.radius > 0, name + " is empty");
        require(glm::all(glm::lessThan(glm::max(-pit.low, pit.high), open)),
                name + " does not fit inside the frame");
        require(ballFits(pit), name + " is too narrow for the ball");
        for (const auto& wall : walls)
            require(!pit.closerThan(1.e-5f, wall) || ballFitsBeside(wall, pit, walls),
                    name + numbered(" is too narrow for the ball beside area", wall.area));
    }
}

// A fill cuts the floor, so nothing else may stand there. Solid walls may overlap each other and the
// pits, and need room for their rounded foot beside everything else.
void validateOpenings(const LevelLayout& level)
{
    constexpr float seam = 1.e-5f;
    std::vector<AreaOutline> placed;
    for (const auto surfaceLevel : {SurfaceLevel::Pit, SurfaceLevel::Floor, SurfaceLevel::Wall})
        for (const auto& outline : outlinesOf(level, surfaceLevel))
        {
            if (!outline.fill && surfaceLevel == SurfaceLevel::Floor)
                continue; // Only painted.
            const auto name = numbered("Area", outline.area);
            require(!outline.fill ||
                        glm::all(glm::lessThan(glm::max(-outline.low, outline.high), openHalfSize(level))),
                    name + " does not fit inside the frame");
            for (const auto& other : placed)
                if (outline.fill ||
                    (other.fill && materialIn(level.materials, other.material).level != SurfaceLevel::Pit))
                    require(!outline.closerThan(outline.fill && other.fill ? seam : wallFillet, other),
                            name + numbered(" overlaps area", other.area));
            placed.push_back(outline);
        }
}

struct OccupiedFloor
{
    FloorArea area;
    std::size_t object;
};

// Every wall must leave room around the objects for its rounded foot.
void validateWalls(const LevelLayout& level)
{
    const auto start = startPlace(level);
    const auto startFloor = FloorArea::disc(start.center, std::max(start.radius, ballRadius));
    for (const auto& wall : outlinesOf(level, SurfaceLevel::Wall))
    {
        const auto name = numbered("Area", wall.area);
        require(contourArea(wall.outline) > 0, name + " is empty");
        for (std::size_t i = 0; i < level.objects.size(); ++i)
            for (const auto& floor : level.objects[i]->footprint())
                require(!wall.closerThan(wallFillet, floor), name + numbered(" overlaps object", i));
        require(!wall.closerThan(wallFillet, startFloor), name + " overlaps the start");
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
    const float lowest = heights.low - terrain.amplitude();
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
                       std::span<const OccupiedFloor> occupied, std::span<const AreaOutline> openings,
                       const std::string& name)
{
    for (const auto& area : footprint)
    {
        require(validArea(area), name + " has an invalid footprint");
        const auto extent = glm::max(glm::abs(area.axis.a), glm::abs(area.axis.b)) + area.radius;
        require(glm::all(glm::lessThan(extent, openHalfSize(level))),
                name + " does not fit inside the frame");
        for (const auto& opening : openings)
            if (opening.closerThan(0, area))
                throw BoardError(name + numbered(" overlaps area", opening.area));
        for (const auto& [other, owner] : occupied)
            if (area.overlaps(other))
                throw BoardError(name + numbered(" overlaps object", owner));
    }
}

void validateObjects(const LevelLayout& level, const TerrainSettings& terrain)
{
    validateAltarCounts(level.objects);
    auto openings = outlinesOf(level, SurfaceLevel::Pit);
    for (const auto& outline : outlinesOf(level, SurfaceLevel::Floor))
        if (outline.fill)
            openings.push_back(outline);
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
        validateFootprint(level, object.footprint(), occupied, openings, name);
        for (const auto& area : object.footprint())
            occupied.push_back({area, i});
    }
}

void validateValues(const LevelDefinition& level)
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
    require(static_cast<std::size_t>(layout.frameMaterial) < layout.materials.size() &&
                materialIn(layout.materials, layout.frameMaterial).level == SurfaceLevel::Wall &&
                !materialIn(layout.materials, layout.frameMaterial).fill,
            "The frame needs a material of a solid wall");
    validateFillHeights(layout, physics.terrain);
    validateAreas(layout);
    validatePits(layout, pitsOf(layout));
    validateOpenings(layout);
}

void validatePlacement(const LevelDefinition& level)
{
    const auto& layout = level.layout;
    validateObjects(layout, level.physics.terrain);
    const auto start = startPlace(layout);
    require(glm::all(glm::lessThan(glm::abs(start.center) + ballRadius, openHalfSize(layout))),
            "The start does not fit inside the frame");
    for (const auto& pit : pitsOf(layout))
        if (pit.closerThan(ballRadius, start.center))
            throw BoardError("The start" + numbered(" overlaps area", pit.area));
    validateWalls(layout);
}
} // namespace

bool ballFits(const Pit& pit)
{
    constexpr float clearance = .0001f;
    const float reach = shaftInset(pit) + ballRadius + clearance;
    constexpr float spacing = .3f; // Between the tested points of a long side.
    const auto& outline = pit.outline;
    for (std::size_t i = 0; i < outline.size(); ++i)
    {
        const auto a = outline[i], b = outline[(i + 1) % outline.size()];
        const int count = std::max(1, int(std::ceil(glm::distance(a, b) / spacing)));
        for (int k = 0; k < count; ++k)
        {
            const auto p = glm::mix(a, b, (float(k) + .5f) / float(count)) + reach * inwardNormal(a, b);
            if (!slidesFree(outline, p, reach, .5f * clearance))
                return false;
        }
    }
    return true;
}

void checkLevel(const LevelDefinition& level)
{
    validateValues(level);
    validatePlacement(level);
}
} // namespace vt

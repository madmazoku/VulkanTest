#include "board/mesh.h"
#include "board/terrain_relief.h"
#include "board_checks.h"
#include "check/level_check.h"
#include "level/contour.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <memory>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
class Slab final : public BoardObject
{
  public:
    explicit Slab(std::vector<glm::vec2> rim, std::shared_ptr<const SeatShape> shape = {})
        : BoardObject(seatOf(std::move(rim), std::move(shape)))
    {
    }

  private:
    static FloorSeat seatOf(std::vector<glm::vec2> rim, std::shared_ptr<const SeatShape> shape)
    {
        FloorSeat seat;
        seat.rim = makeOutline(std::move(rim));
        seat.shape = std::move(shape);
        return seat;
    }
};

// Lifts the whole slab and the ground at its rim.
class Step final : public SeatShape
{
  public:
    static constexpr float rise = .15f;
    float height(glm::vec2) const override
    {
        return rise;
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {rise, {}, glm::mat2(0)};
    }
    HeightRange heights() const override
    {
        return {rise, rise};
    }
};

// A tilted plane: no part of the rim is level.
class Tilt final : public SeatShape
{
  public:
    static constexpr glm::vec2 slope{.06f, .05f};
    float height(glm::vec2 offset) const override
    {
        return glm::dot(slope, offset);
    }
    SeatEdge edge(glm::vec2 offset) const override
    {
        return {height(offset), slope, glm::mat2(0)};
    }
    HeightRange heights() const override
    {
        return {-.5f, .5f};
    }
};

// A wide bay, a narrow one and a sharp point, like a leaf.
std::vector<glm::vec2> leaf()
{
    return {{-3.1f, -2.2f}, {3.3f, -2.7f}, {5.2f, .1f},   {2.9f, 2.3f},  {2.6f, -.9f}, {-.3f, -.8f},
            {-.4f, 2.4f},   {-1.1f, 2.5f}, {-1.3f, -.4f}, {-1.6f, 2.5f}, {-3.2f, 2.1f}};
}

// Its sides and corners lie exactly on the lines of the floor grid.
std::vector<glm::vec2> gridBracket()
{
    std::vector<glm::vec2> contour;
    for (const auto corner :
         {glm::ivec2(-10, -10), glm::ivec2(10, -10), glm::ivec2(10, 10), glm::ivec2(5, 10), glm::ivec2(5, 0),
          glm::ivec2(0, 0), glm::ivec2(0, -5), glm::ivec2(-10, -5)})
        contour.push_back(glm::vec2(corner) * terrainSpacing);
    return contour;
}

std::vector<glm::vec2> turned(std::vector<glm::vec2> contour, float degrees)
{
    const float angle = glm::radians(degrees);
    for (auto& p : contour)
        p = {std::cos(angle) * p.x - std::sin(angle) * p.y, std::sin(angle) * p.x + std::cos(angle) * p.y};
    return contour;
}

LevelDefinition levelWith(std::vector<glm::vec2> rim, float relief,
                          std::shared_ptr<const SeatShape> shape = {})
{
    LevelDefinition level;
    level.layout.halfSize = {8, 8};
    level.layout.spawn = {-7, -7};
    level.layout.floorPatternSeed = 412;
    level.physics.terrain = {relief, TerrainSettings::minScale};
    level.layout.objects = {std::make_shared<Slab>(std::move(rim), std::move(shape))};
    return level;
}

void checkTiltedSlab(const LevelDefinition& level)
{
    checkLevel(level);
    const BoardMesh mesh(level);
    checkFloorEdges(mesh);
    const auto& rim = level.layout.objects[0]->seat().rim;
    // Without relief the slab and the ground at its rim lie in one tilted plane.
    float error = 0;
    for (const auto& v : mesh.vertices())
        if (rim.closerThan(.001f, glm::vec2(v)))
            error = std::max(error, std::abs(v.z - glm::dot(Tilt::slope, glm::vec2(v))));
    if (level.physics.terrain.relief == 0)
        expect(error < .0005f, "A rim of any shape may be tilted");
}

void checkSlab(const LevelDefinition& level, float rise = 0)
{
    checkLevel(level);
    const BoardMesh mesh(level);
    checkFloorEdges(mesh);
    const auto& rim = level.layout.objects[0]->seat().rim;
    const float height = mesh.floorHeight(rim.outline.front());
    float area = 0, unevenness = 0;
    for (const auto& triangle : mesh.triangles())
    {
        if (triangle.owner.part != BoardPart::Object)
            continue;
        const auto [i, j, k] = triangle.vertices;
        const auto a = mesh.vertices()[i], b = mesh.vertices()[j], c = mesh.vertices()[k];
        area += .5f * glm::cross(b - a, c - a).z;
        for (const auto v : {a, b, c})
            unevenness = std::max(unevenness, std::abs(v.z - height));
    }
    expectNear({{area, contourArea(rim.outline), .01}}, "A slab of any shape fills its rim exactly");
    expect(unevenness < .0001f, "A slab without a shape of its own is level");
    if (level.physics.terrain.relief == 0)
        expectNear({{height, rise, .0001}}, "On flat ground a slab stands at its own height");
}

void checkGroundAround(const LevelDefinition& level)
{
    LevelDefinition open = level;
    open.layout.objects.clear();
    const BoardMesh mesh(level), untouched(open);
    const auto& rim = level.layout.objects[0]->seat().rim;
    const float height = mesh.floorHeight(rim.outline.front());
    bool flat = true, relief = false;
    for (const auto& v : mesh.vertices())
    {
        const glm::vec2 p(v);
        if (glm::abs(p.x) > 7.5f || glm::abs(p.y) > 7.5f)
            continue;
        if (rim.closerThan(terrainSpacing, p))
            flat &= std::abs(v.z - height) < .0001f;
        else if (!rim.closerThan(2.f, p))
            relief |= std::abs(v.z - untouched.floorHeight(p)) > .0001f;
    }
    expect(flat, "The ground beside the rim is level with the slab, also in its bays");
    expect(!relief, "The ground changes only near the slab");
    expect(mesh.maxTerrainSlope() < 65.f,
           "The ground in the bays is no steeper than elsewhere on rough boards");
}
} // namespace

void seatShapeChecks()
{
    for (const float relief : {0.f, TerrainSettings::maxRelief})
    {
        for (const float angle : {0.f, 17.f, 90.f, 211.f})
            checkSlab(levelWith(turned(leaf(), angle), relief));
        for (const float angle : {0.f, 90.f, 180.f, 270.f})
            checkSlab(levelWith(turned(gridBracket(), angle), relief));
        checkTiltedSlab(levelWith(leaf(), relief, std::make_shared<Tilt>()));
        checkTiltedSlab(levelWith(gridBracket(), relief, std::make_shared<Tilt>()));
    }
    checkSlab(levelWith(leaf(), 0, std::make_shared<Step>()), Step::rise);
    checkSlab(levelWith(gridBracket(), 0, std::make_shared<Step>()), Step::rise);
    checkGroundAround(levelWith(leaf(), TerrainSettings::maxRelief));
    checkGroundAround(levelWith(gridBracket(), TerrainSettings::maxRelief));
}
} // namespace vt::checks

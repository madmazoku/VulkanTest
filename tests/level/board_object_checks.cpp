#include "check/level_check.h"
#include "level/altar.h"
#include "level/board_error.h"
#include "level/contour.h"
#include "level_checks.h"
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
class Decoration : public BoardObject
{
  public:
    Decoration() : BoardObject({}, 1) {}
};

class InvalidHold : public BoardObject
{
  public:
    InvalidHold() : BoardObject(FloorSeat{{2, 2}, {}, {}, {}}, 1) {}
    std::optional<HoldRule> holdRule() const override
    {
        return HoldRule{HoldZone::disc(seat().center, .3f), 0};
    }
};

// Writes down what an object asks for: r(espawn), c(apture) or f(inish).
class RequestLog final : public RunControl
{
  public:
    bool respawnHere() override
    {
        requests += 'r';
        return true;
    }
    void captureCheckpoint() override
    {
        requests += 'c';
    }
    void finish() override
    {
        requests += 'f';
    }

    std::string requests;
};

std::string onRunStart(const BoardObject& object)
{
    RequestLog log;
    object.onRunStart(log);
    return log.requests;
}

std::string onHold(const BoardObject& object)
{
    RequestLog log;
    object.onHold(log);
    return log.requests;
}

void invalidObjectChecks()
{
    for (const auto& invalid : BoardObjects{nullptr, std::make_shared<InvalidHold>()})
    {
        LevelDefinition bad;
        bad.layout.objects = {invalid};
        bool rejected = false;
        try
        {
            checkLevel(bad);
        }
        catch (const BoardError&)
        {
            rejected = true;
        }
        expect(rejected, "Missing objects and invalid hold rules are rejected");
    }
}

void footprintChecks()
{
    LevelDefinition arrow;
    arrow.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(0), 1.f)};
    arrow.layout.areas = {circularPit({2.24f, 0}, .60f)};
    bool overlapRejected = false;
    try
    {
        checkLevel(arrow);
    }
    catch (const BoardError&)
    {
        overlapRejected = true;
    }
    expect(overlapRejected, "A pit cannot intersect a checkpoint arrow");
    arrow.layout.areas = {circularPit({2.1f, 2.1f}, .60f)};
    checkLevel(arrow);

    expect(!Decoration().holdRule() && !Decoration().materialAt({0, 0}),
           "An object needs neither a trigger nor a material");

    class StripObject final : public BoardObject
    {
      public:
        StripObject() : BoardObject({}, .2f, {{{{{-2, 0}, {2, 0}}, .2f}, BoardMaterial::Stone}}) {}
    };
    const StripObject strip;
    expect(strip.materialAt({1.9f, 0}) == BoardMaterial::Stone && strip.occupies({1.9f, 0}) &&
               !strip.occupies({1.9f, .3f}),
           "Elongated parts keep their material and occupancy along the entire strip");
    expectNear({{strip.outerRadius(), 2.2f, 1e-5f}}, "The footprint determines the broad-phase radius");
    expect(strip.overlapsFloor(FloorArea::disc({1.9f, 0}, .15f)) &&
               !strip.overlapsFloor(FloorArea::disc({0, 1.5f}, .15f)),
           "The footprint includes the entire strip without reserving its bounding circle");
    LevelDefinition stripLevel;
    stripLevel.layout.objects = {std::make_shared<StripObject>()};
    stripLevel.layout.areas = {circularPit({2.5f, 0}, .7f)};
    bool stripRejected = false;
    try
    {
        checkLevel(stripLevel);
    }
    catch (const BoardError&)
    {
        stripRejected = true;
    }
    expect(stripRejected, "A seatless floor part cannot overlap a pit");
    stripLevel.layout.areas = {circularPit({0, 1.5f}, .7f)};
    checkLevel(stripLevel);
}

// A slab given by its rim alone, or with triangles of its own.
class Slab final : public BoardObject
{
  public:
    explicit Slab(std::vector<glm::vec2> rim, SeatMesh mesh = {}) : BoardObject(seatOf(std::move(rim), mesh))
    {
    }

  private:
    static FloorSeat seatOf(std::vector<glm::vec2> rim, const SeatMesh& mesh)
    {
        FloorSeat seat;
        seat.rim = makeOutline(std::move(rim));
        seat.mesh = mesh;
        return seat;
    }
};

class Stand final : public BoardObject
{
  public:
    Stand(FloorSeat seat, const BodyMesh& solid, glm::vec3 foot = {},
          BoardMaterial material = BoardMaterial::Stone)
        : BoardObject(std::move(seat), 0, {}, {},
                      {{std::make_shared<const BodyShape>(BodyShape{solid, solid}), foot, material}})
    {
    }
};

bool accepted(const BoardObjects& objects, std::vector<BoardArea> areas = {})
{
    LevelDefinition level;
    level.layout.halfSize = {6, 6};
    level.layout.spawn = {-5, -5};
    level.layout.objects = objects;
    level.layout.areas = std::move(areas);
    try
    {
        checkLevel(level);
        return true;
    }
    catch (const BoardError&)
    {
        return false;
    }
}

void slabShapeChecks()
{
    // The bay in the middle is wide enough for another object.
    const std::vector<glm::vec2> bay{{-3, -2},   {3, -2},     {3, 2},     {1.5f, 2},
                                     {1.5f, -1}, {-1.5f, -1}, {-1.5f, 2}, {-3, 2}};
    const auto slab = std::make_shared<Slab>(bay);
    const auto small = [](glm::vec2 p)
    { return std::make_shared<Slab>(std::vector{p, p + glm::vec2(1, 0), p + glm::vec2(1, 1)}); };
    expect(slab->occupies({2, 0}) && !slab->occupies({0, 1}) && !slab->materialAt({2, 0}),
           "A slab of any shape is occupied inside its rim and shows the ground by default");
    expectNear({{slab->outerRadius(), std::sqrt(13.f), 1e-5f}}, "The farthest corner sets the outer radius");
    expect(accepted({slab}) && accepted({slab, small({-.5f, 0})}) && !accepted({slab, small({1, 0})}) &&
               !accepted({slab, small({1.8f, 0})}) && !accepted({slab, small({5.5f, 0})}),
           "Objects may stand in the bay of another one, but not on it and not in the frame");
    expect(accepted({slab}, {circularPit({0, .8f}, .8f)}) && !accepted({slab}, {circularPit({0, .8f}, 1.6f)}),
           "A pit may lie in the bay of a slab, but not reach under it");

    const std::vector<glm::vec2> square{{0, 0}, {1, 0}, {1, 1}, {0, 1}};
    const auto meshed = [&](std::vector<std::array<std::uint32_t, 3>> triangles)
    { return accepted({std::make_shared<Slab>(square, SeatMesh{{glm::vec2(.5f)}, std::move(triangles)})}); };
    expect(meshed({{0, 1, 4}, {1, 2, 4}, {2, 3, 4}, {3, 0, 4}}) && meshed({{0, 1, 2}, {0, 2, 3}}),
           "The triangles of a slab may use points inside its rim");
    expect(!meshed({{0, 1, 4}, {1, 2, 4}, {2, 3, 4}}) && !meshed({{0, 1, 5}}) &&
               !meshed({{1, 0, 2}, {0, 2, 3}}),
           "Triangles that leave a hole, name no point or face down are rejected");
}

void bodyChecks()
{
    // A cone with a sharp edge around its base.
    const glm::vec2 cone[] = {{0, 0}, {.5f, 0}, {.5f, 0}, {0, 1}};
    const auto mesh = revolve(cone, 64);
    expect(closedBody(mesh) && mesh.points.size() == 2 + 2 * 64 && mesh.triangles.size() == 2 * 64,
           "A solid of revolution is closed and repeats the points of a sharp edge");
    expectNear({{bodyVolume(mesh), 3.14159f * .25f / 3, .001}}, "A solid of revolution faces outwards");

    const auto stands =
        [&](const BodyMesh& solid, glm::vec3 foot = {}, BoardMaterial material = BoardMaterial::Stone)
    { return accepted({std::make_shared<Stand>(roundSeat({0, 0}, 1), solid, foot, material)}); };
    expect(stands(mesh) && stands(mesh, {.4f, 0, .5f}), "A body may stand anywhere on its slab");
    expect(!stands(mesh, {.6f, 0, 0}) && !stands(mesh, {0, 0, 1.5f}) &&
               !stands(mesh, {}, BoardMaterial{200}) &&
               !accepted({std::make_shared<Stand>(FloorSeat{}, mesh)}),
           "A body beyond the slab, above the walls, of no material or without a slab is rejected");
    auto open = mesh, inverted = mesh, broken = mesh;
    open.triangles.pop_back();
    for (auto& [a, b, c] : inverted.triangles)
        std::swap(b, c);
    broken.triangles[0][0] = 1000;
    expect(!stands(open) && !stands(inverted) && !stands(broken) && !stands({}),
           "The ball needs a closed surface that faces outwards");
}

void altarContractChecks()
{
    for (float height :
         {-1.f, std::numeric_limits<float>::infinity(), std::numeric_limits<float>::quiet_NaN()})
    {
        bool startRejected = false, goalRejected = false;
        try
        {
            StartAltar invalid({}, 1.f, height);
        }
        catch (const BoardError&)
        {
            startRejected = true;
        }
        try
        {
            GoalAltar invalid({}, 1.f, height);
        }
        catch (const BoardError&)
        {
            goalRejected = true;
        }
        expect(startRejected && goalRejected, "Invalid hill heights and cup depths are rejected");
    }
    const StartAltar start(glm::vec2(-1, 0));
    expect(!start.holdRule(), "The start is not activated by the ball");

    const GoalAltar goal(glm::vec2(1, 0));
    const auto finish = goal.holdRule();
    expect(finish && finish->zone.area.axis.a == goal.seat().center &&
               finish->zone.area.axis.b == goal.seat().center && finish->zone.area.radius < goal.radius() &&
               finish->zone.maxSpeed < 1 && finish->ticks > 1,
           "The goal wants the ball to settle in its middle");

    const CheckpointAltar checkpoint(glm::vec2(1, 2));
    const auto capture = checkpoint.holdRule();
    expect(!checkpoint.seat().shape && capture && capture->zone.area.axis.a == checkpoint.seat().center &&
               capture->zone.area.axis.b == checkpoint.seat().center &&
               capture->zone.area.radius < checkpoint.radius(),
           "A checkpoint is a flat slab captured inside its channel");

    const auto& slab = checkpoint.seat();
    const auto along = [&](glm::vec2 direction, float distance)
    { return checkpoint.materialAt(slab.center + direction * (distance * checkpoint.radius())); };
    expect(checkpoint.materialAt(slab.center) == BoardMaterial::Stone &&
               along({1, 0}, 1.5f) == BoardMaterial::Stone && along({0, -1}, 1.5f) == BoardMaterial::Stone,
           "The slab and the arrows of an altar are stone");
    expect(!along(glm::normalize(glm::vec2(1, 1)), 1.5f) && !along({1, 0}, 1.9f),
           "The ground shows between the arrows and beyond them");
    expect(!start.materialAt(start.seat().center + glm::vec2(1.158f * start.radius(), 0)),
           "The baked gap between the start slab and arrow has no stone contact material");
    expect(goal.materialAt(goal.seat().center + glm::vec2(.79f * goal.radius(), 0)) == BoardMaterial::Cup &&
               goal.materialAt(goal.seat().center + glm::vec2(.81f * goal.radius(), 0)) ==
                   BoardMaterial::Stone,
           "The braking mosaic reaches the centre of the jewelled channel");
    expect(goal.cup() && goal.materialAt(goal.seat().center) == BoardMaterial::Cup &&
               !GoalAltar(glm::vec2(0), 1, 0).cup(),
           "A cup covers the stone in the middle of the goal");

    expect(onRunStart(start) == "r" && onRunStart(goal).empty() && onRunStart(checkpoint).empty(),
           "Only the start decides where a run begins");
    expect(onHold(goal) == "f" && onHold(checkpoint) == "rc",
           "The goal finishes the run, a checkpoint is captured and takes the ball back");
    expect(onRunStart(Decoration()).empty() && onHold(Decoration()).empty(),
           "An object ignores the events of a run by default");
}

void objectLookupChecks()
{
    LevelDefinition level;
    expect(startPlace(level.layout).center == level.layout.spawn &&
               startPlace(level.layout).radius == ballRadius && level.layout.objects.empty(),
           "A board without altars starts at its spawn point");

    const auto first = std::make_shared<CheckpointAltar>(glm::vec2(0, 1)),
               second = std::make_shared<CheckpointAltar>(glm::vec2(0, -1)),
               third = std::make_shared<CheckpointAltar>(glm::vec2(2, -1));
    level.layout.objects = {first, std::make_shared<Decoration>(), second,
                            std::make_shared<StartAltar>(glm::vec2(3, 1)), third};
    expect(objectsOf<CheckpointAltar>(level.layout.objects) ==
                   std::vector<const CheckpointAltar*>{first.get(), second.get(), third.get()} &&
               indicesOf<CheckpointAltar>(level.layout.objects) == std::vector<std::size_t>{0, 2, 4},
           "The type lookup keeps the order of matching objects");
    expect(firstOf<StartAltar>(level.layout.objects) && !firstOf<GoalAltar>(level.layout.objects),
           "An altar is found by its class");
    expectEqual(startPlace(level.layout).center, glm::vec2(3, 1),
                "The start altar decides where the run starts");
}
} // namespace

void boardObjectChecks()
{
    invalidObjectChecks();
    footprintChecks();
    slabShapeChecks();
    bodyChecks();
    altarContractChecks();
    objectLookupChecks();
}
} // namespace vt::checks

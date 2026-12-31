#include "level/altar.h"
#include "level/board_error.h"
#include "level/validate_level.h"
#include "level_checks.h"
#include <glm/geometric.hpp>
#include <limits>
#include <memory>
#include <string>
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
    InvalidHold() : BoardObject(FloorSeat{{2, 2}, 0, 1, {}}, 1) {}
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
            validatePlacement(bad);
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
        validatePlacement(arrow);
    }
    catch (const BoardError&)
    {
        overlapRejected = true;
    }
    expect(overlapRejected, "A pit cannot intersect a checkpoint arrow");
    arrow.layout.areas = {circularPit({2.1f, 2.1f}, .60f)};
    validatePlacement(arrow); // The complete circular socket, including its apron, clears the pit.

    expect(!Decoration().holdRule() && !Decoration().materialAt({0, 0}),
           "An object needs neither a trigger nor a material");

    class StripObject final : public BoardObject
    {
      public:
        StripObject()
            : BoardObject(FloorSeat{{0, 0}, 0, 1, {}}, .2f,
                          {{{{{-2, 0}, {2, 0}}, .2f}, BoardMaterial::Stone}})
        {
        }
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
        validatePlacement(stripLevel);
    }
    catch (const BoardError&)
    {
        stripRejected = true;
    }
    expect(stripRejected, "A seatless floor part cannot overlap a pit");
    stripLevel.layout.areas = {circularPit({0, 1.5f}, .7f)};
    validatePlacement(stripLevel);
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
               finish->zone.area.axis.b == goal.seat().center &&
               finish->zone.area.radius < goal.seat().radius && finish->zone.maxSpeed < 1 &&
               finish->ticks > 1,
           "The goal wants the ball to settle in its middle");

    const CheckpointAltar checkpoint(glm::vec2(1, 2));
    const auto capture = checkpoint.holdRule();
    expect(!checkpoint.seat().shape && capture && capture->zone.area.axis.a == checkpoint.seat().center &&
               capture->zone.area.axis.b == checkpoint.seat().center &&
               capture->zone.area.radius < checkpoint.seat().radius,
           "A checkpoint is a flat slab captured inside its channel");

    const auto& slab = checkpoint.seat();
    const auto along = [&](glm::vec2 direction, float distance)
    { return checkpoint.materialAt(slab.center + direction * (distance * slab.radius)); };
    expect(checkpoint.materialAt(slab.center) == BoardMaterial::Stone &&
               along({1, 0}, 1.5f) == BoardMaterial::Stone && along({0, -1}, 1.5f) == BoardMaterial::Stone,
           "The slab and the arrows of an altar are stone");
    expect(!along(glm::normalize(glm::vec2(1, 1)), 1.5f) && !along({1, 0}, 1.9f),
           "The ground shows between the arrows and beyond them");
    expect(!start.materialAt(start.seat().center + glm::vec2(1.158f * start.seat().radius, 0)),
           "The baked gap between the start slab and arrow has no stone contact material");
    expect(goal.materialAt(goal.seat().center + glm::vec2(.79f * goal.seat().radius, 0)) ==
                   BoardMaterial::Cup &&
               goal.materialAt(goal.seat().center + glm::vec2(.81f * goal.seat().radius, 0)) ==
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
    altarContractChecks();
    objectLookupChecks();
}
} // namespace vt::checks

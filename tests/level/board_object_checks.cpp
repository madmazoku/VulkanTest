#include "level/altar.h"
#include "level_checks.h"
#include <memory>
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
} // namespace

void boardObjectChecks()
{
    LevelDefinition level;
    expect(startPlace(level).center == level.spawn && startPlace(level).radius == level.ball.radius &&
               level.checkpointCount() == 0,
           "A board without altars starts at its spawn point");

    const StartAltar start(glm::vec2(-1, 0));
    expect(!start.holdRule(), "The start is not activated by the ball");

    const GoalAltar goal(glm::vec2(1, 0));
    const auto finish = goal.holdRule();
    expect(finish && finish->zone.center == goal.seat().center && finish->zone.radius < goal.seat().radius &&
               finish->zone.maxSpeed < 1 && finish->ticks > 1,
           "The goal wants the ball to settle in its middle");

    const CheckpointAltar checkpoint(glm::vec2(1, 2));
    const auto capture = checkpoint.holdRule();
    expect(!checkpoint.seat().shape && capture && capture->zone.center == checkpoint.seat().center &&
               capture->zone.radius < checkpoint.seat().radius,
           "A checkpoint is a flat slab captured inside its channel");

    expect(!Decoration().holdRule(), "An object needs no trigger");

    const auto first = std::make_shared<CheckpointAltar>(glm::vec2(0, 1)),
               second = std::make_shared<CheckpointAltar>(glm::vec2(0, -1)),
               third = std::make_shared<CheckpointAltar>(glm::vec2(2, -1));
    level.objects = {first, std::make_shared<Decoration>(), second,
                     std::make_shared<StartAltar>(glm::vec2(3, 1)), third};
    expect(objectsOf<CheckpointAltar>(level.objects) ==
                   std::vector<const CheckpointAltar*>{first.get(), second.get(), third.get()} &&
               level.checkpointCount() == 3,
           "A board takes any number of checkpoints and keeps their order");
    expect(firstOf<StartAltar>(level.objects) && !firstOf<GoalAltar>(level.objects),
           "An altar is found by its class");
    expect(startPlace(level).center == glm::vec2(3, 1), "The start altar decides where the run starts");
}
} // namespace vt::checks

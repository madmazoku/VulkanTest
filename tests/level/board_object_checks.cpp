#include "level/altar.h"
#include "level_checks.h"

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
    LevelLayout layout;
    layout.checkpoints[1] = {{1, 2}, .5f};
    const auto objects = layout.objects();
    expect(objects.size() == 3, "A disabled checkpoint does not stand on the board");
    if (objects.size() != 3)
        return;
    expect(objects[0]->seat().center == layout.start && !objects[0]->holdRule(),
           "The start comes first and is not activated by the ball");

    const auto goal = objects[1]->holdRule();
    expect(goal && goal->zone.center == layout.goal && goal->zone.radius < layout.goalRadius &&
               goal->zone.maxSpeed < 1 && goal->ticks > 1,
           "The goal wants the ball to settle in its middle");

    const auto* checkpoint = dynamic_cast<const CheckpointAltar*>(objects[2].get());
    const auto capture = objects[2]->holdRule();
    expect(checkpoint && checkpoint->index() == 1, "A checkpoint remembers its slot in the layout");
    expect(capture && capture->zone.center == layout.checkpoints[1].center &&
               capture->zone.radius == layout.checkpoints[1].captureRadius(),
           "A checkpoint is captured inside its capture radius");

    expect(!Decoration().holdRule(), "An object needs no trigger");
}
} // namespace vt::checks

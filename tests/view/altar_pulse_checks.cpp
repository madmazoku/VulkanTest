#include "view/altar_pulses.h"
#include "view_checks.h"

namespace vt::checks
{
void altarPulseChecks()
{
    AltarPulses pulses;
    WorldFrame world;
    constexpr AltarPulses::Strengths rest{};
    expect(pulses.update(world, 1) == rest, "Altars rest until something completes");

    world.activeCheckpoint = 1;
    expect(pulses.update(world, 2) == rest, "A pulse grows from zero");
    const auto surge = pulses.update(world, 2.1f);
    expect(surge[3] > .5f && surge[0] == 0 && surge[1] == 0 && surge[2] == 0,
           "Only the activated checkpoint flashes");
    expect(pulses.update(world, 2.3f)[3] < 0, "The surge is followed by a dip");
    expect(pulses.update(world, 3) == rest, "A pulse ends and does not repeat for the same checkpoint");

    world.goal = GoalState::Complete;
    pulses.update(world, 4);
    expect(pulses.update(world, 4.1f)[1] > .5f, "The finish flashes on completion");
    expect(pulses.update(world, 3.5f) == rest, "Moving back in time ends the pulse");

    pulses.reset();
    pulses.update(world, 5);
    const auto replay = pulses.update(world, 5.1f);
    expect(replay[1] > .5f && replay[3] > .5f, "A reset forgets what has already been shown");
}
} // namespace vt::checks

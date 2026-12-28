#include "level/altar.h"
#include "view/altar_pulses.h"
#include "view/altar_sites.h"
#include "view_checks.h"

namespace vt::checks
{
void altarPulseChecks()
{
    AltarPulses pulses;
    const BoardObjects objects = {
        std::make_shared<CheckpointAltar>(glm::vec2(0, 3)), std::make_shared<GoalAltar>(glm::vec2(0, 0)),
        std::make_shared<StartAltar>(glm::vec2(3, 0)), std::make_shared<CheckpointAltar>(glm::vec2(3, 3))};
    const AltarLayout altars(objects);
    const auto sites = altars.sites();
    expect(sites.size() == 4 && sites[0].site == 0 && sites[0].object == 2 && sites[1].site == 1 &&
               sites[1].object == 1 && sites[2].site == 2 && sites[2].object == 0 && sites[3].site == 3 &&
               sites[3].object == 3,
           "Altars find their drawing sites in any order of the list");
    const AltarLayout missing({objects[3]});
    expect(missing.sites().size() == 1 && missing.sites()[0].site == 2 && !missing.goal(),
           "Missing altars leave their sites empty");
    const BoardObjects extraCheckpoints = {std::make_shared<CheckpointAltar>(glm::vec2(-2, 0)),
                                           std::make_shared<CheckpointAltar>(glm::vec2(0, 0)),
                                           std::make_shared<CheckpointAltar>(glm::vec2(2, 0))};
    expectEqual(AltarLayout(extraCheckpoints).sites().size(), 2,
                "Extra checkpoints cannot exceed the available altar sites");

    WorldFrame world;
    constexpr AltarPulses::Strengths rest{};
    expect(pulses.update(altars, world, 1) == rest, "Altars rest until something completes");

    world.respawnObject = 2;
    pulses.update(altars, world, 1.1f);
    expect(pulses.update(altars, world, 1.2f) == rest, "The start of a run does not flash the start");

    world.respawnObject = 3;
    expect(pulses.update(altars, world, 2) == rest, "A pulse grows from zero");
    const auto surge = pulses.update(altars, world, 2.1f);
    expect(surge[3] > .5f && surge[0] == 0 && surge[1] == 0 && surge[2] == 0,
           "Only the activated checkpoint flashes");
    expect(pulses.update(altars, world, 2.3f)[3] < 0, "The surge is followed by a dip");
    expect(pulses.update(altars, world, 3) == rest,
           "A pulse ends and does not repeat for the same checkpoint");

    world.finished = true;
    pulses.update(altars, world, 4);
    expect(pulses.update(altars, world, 4.1f)[1] > .5f, "The finish flashes on completion");
    expect(pulses.update(altars, world, 3.5f) == rest, "Moving back in time ends the pulse");

    world.finished = false;
    world.respawnObject = 2;
    expect(pulses.update(altars, world, 4.2f, 1) == rest && pulses.update(altars, world, 4.3f, 1) == rest,
           "A new attempt cancels the previous pulse");
    world.finished = true;
    world.respawnObject = 3;
    pulses.reset();
    pulses.update(altars, world, 5);
    const auto replay = pulses.update(altars, world, 5.1f);
    expect(replay[1] > .5f && replay[3] > .5f, "A reset forgets what has already been shown");
}
} // namespace vt::checks

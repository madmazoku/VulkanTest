#include "play_checks.h"
#include <algorithm>

namespace vt::checks
{
void grassTrailChecks()
{
    GrassTrail trail;
    const auto touch = [&](unsigned tick, glm::vec2 point)
    { trail.update(tick, FloorContact{BoardMaterial::Lawn, 0, point}); };
    for (unsigned i = 0; i <= 240; ++i)
    {
        // A turn followed by a reversal and a change of speed on the same line.
        if (i <= 80)
            touch(i, {.04f * i, 0});
        else if (i <= 160)
            touch(i, {3.2f, .04f * (i - 80)});
        else
            touch(i, {3.2f, 3.2f - .02f * (i - 160)});
    }
    const auto path = trail.samples();
    expect(!path.empty() && path.size() <= GrassTrail::capacity && path.front().tick == 0 &&
               path.back().tick == 240 && std::ranges::count(path, true, &GrassTrail::Sample::start) == 1,
           "A compressed continuous roll retains its endpoints and has no gaps");
    expect(std::ranges::find(path, 80, &GrassTrail::Sample::tick) != path.end() &&
               std::ranges::find(path, 160, &GrassTrail::Sample::tick) != path.end(),
           "Compression preserves a tight turn and a bounce");
    for (unsigned i = 241; i <= 350; ++i)
        touch(i, {3.2f, 1.6f});
    expect(std::ranges::find(trail.samples(), 240, &GrassTrail::Sample::tick) != trail.samples().end(),
           "Standing still must not refresh the approach to the stopping point");
    trail.update(351, {});
    touch(352, {2, 1});
    expect(trail.samples().back().start, "Grass after gravel starts a separate stroke");
    trail.update(352 + GrassTrail::lifetimeTicks - 1, {});
    expectEqual(trail.samples().size(), 1, "The last footprint recovers for three simulation seconds");
    trail.update(352 + GrassTrail::lifetimeTicks, {});
    expect(trail.samples().empty(), "No footprint survives the recovery period");
    for (unsigned i = 0; i < 100; ++i)
    {
        touch(800 + 2 * i, {float(i), 0});
        trail.update(801 + 2 * i, {});
    }
    expect(trail.samples().size() == GrassTrail::capacity &&
               std::ranges::all_of(trail.samples(), &GrassTrail::Sample::start),
           "Even when full, disconnected prints cannot become a continuous line");

    LevelDefinition level;
    BoardSimulation ride(level);
    steps(ride, 48, {1, 0});
    const auto takeoff = ride.frame().tick;
    ride.step({{}, 0, {}, ride.hopSpeed()});
    steps(ride, 30);
    expect(!ride.frame().floorContact && !ride.frame().grassTrail.samples().empty() &&
               ride.frame().grassTrail.samples().back().tick == takeoff,
           "Airborne travel leaves no marks after takeoff");
    bool stamped = false;
    for (int i = 0; i < 120 && !ride.frame().floorContact; ++i)
    {
        ride.step({{}, 0});
        const auto marks = ride.frame().grassTrail.samples();
        if (!marks.empty() && marks.back().tick == ride.frame().tick && !ride.frame().floorContact)
            stamped |= marks.back().start;
    }
    expect(stamped && ride.frame().floorContact, "A brief landing before rebound leaves a separate mark");
    ride.restartWithPhysics(level.physics);
    expect(ride.frame().grassTrail.samples().size() == 1 &&
               ride.frame().grassTrail.samples().front().point == level.layout.spawn,
           "Restarting with physics edits leaves only the new spawn contact");
    steps(ride, 60, {1, 0});
    steps(ride, 1600);
    const auto rest = ride.frame().grassTrail.samples();
    expect(rest.size() == 1 && rest.front().start && rest.front().tick == ride.frame().tick,
           "After the approach has recovered only the footprint under the resting ball remains");

    // The trail belongs to the material, not to its number.
    level.layout.materialRegions = {circleRegion(level.layout.spawn, 20, BoardMaterial::Gravel)};
    ride.reset(level);
    steps(ride, 48, {1, 0});
    expect(ride.frame().grassTrail.samples().empty(), "Gravel keeps no trail");
    level.layout.materials.push_back({{}, .5f, true});
    level.layout.materialRegions[0].material = static_cast<BoardMaterial>(level.layout.materials.size() - 1);
    ride.reset(level);
    steps(ride, 48, {1, 0});
    expect(ride.frame().grassTrail.samples().size() > 1, "A new material can keep a trail");
}
} // namespace vt::checks

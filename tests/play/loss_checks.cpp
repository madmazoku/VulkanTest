#include "play_checks.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void lavaFallChecks()
{
    auto largeLevel = makePrototypeLevel();
    // Approach the rim on a line that misses the center of the hole.
    largeLevel.layout.holes.front().center.y -= .25f;
    const glm::vec2 start = startPlace(largeLevel.layout).center;
    BoardSimulation prototype(largeLevel);
    expectEqual(largeLevel.layout.halfSize, glm::vec2(8, 10),
                "The playable prototype uses the expanded board");
    const auto firstHole = largeLevel.layout.holes.front();
    bool rolledOverLip = false;
    for (int i = 0; i < 300 && !prototype.frame().fall; ++i)
    {
        prototype.step({{1, 0}, 25});
        const auto& frame = prototype.frame();
        const float inset =
            firstHole.radius - glm::distance(glm::vec2(frame.ball.position), firstHole.center);
        rolledOverLip |= inset > .06f && !frame.fall && frame.ball.position.z < ballRadius;
    }
    const auto entry = prototype.frame().ball;
    const auto deathRunTicks = prototype.frame().runTicks();
    const auto firstDeparture = prototype.frame().runStartTick;
    expect(prototype.frame().losses == 1 && prototype.frame().respawns == 0 && firstDeparture,
           "Count the first loss immediately at lava contact");
    expect(rolledOverLip && prototype.frame().fall && entry.position.z < -ballRadius && entry.velocity.z < 0,
           "Loss is confirmed only below the mouth after a continuous descent over the rim");
    const auto fall = prototype.frame().fall.value_or(Fall{});
    expect(fall.intoLava && fall.startTick == prototype.frame().tick &&
               entry.position.z - ballRadius <= lavaHeight &&
               glm::distance(glm::vec2(fall.origin), firstHole.center) < firstHole.radius &&
               std::abs(fall.origin.z - ballRadius - lavaHeight) < .0001f,
           "The loss records when and where the ball hit the lava surface");
    steps(prototype, 8);
    expect(prototype.frame().fall && prototype.frame().ball.position.z < entry.position.z,
           "A confirmed loss continues along the simulated trajectory");
    steps(prototype, 52);
    expect(prototype.frame().fall && prototype.frame().fall->startTick == prototype.frame().tick - 60,
           "The moment of contact stays known while the ball sinks");
    int waiting = 60;
    while (!prototype.frame().respawns && waiting < 145)
    {
        prototype.step({{}, 25});
        ++waiting;
    }
    expectEqual(waiting, 72, "The respawn timer starts at lava contact and lasts exactly 0.6 seconds");
    const auto marks = prototype.frame().grassTrail.samples();
    expect(!marks.empty() && marks.back().tick < prototype.frame().tick,
           "The prints before the pit survive, and the stone of the start takes none");
    const auto lastPrint = marks.empty() ? 0 : marks.back().tick;
    expect(!prototype.frame().fall && prototype.frame().respawns == 1 &&
               prototype.frame().ball.position ==
                   glm::vec3(start, prototype.mesh()->floorHeight(start) + ballRadius) &&
               glm::length(prototype.frame().ball.velocity) == 0 &&
               glm::length(prototype.frame().ball.angularVelocity) == 0,
           "The same layout respawns a stationary ball at its start");
    expect(prototype.frame().runStartTick == firstDeparture &&
               prototype.frame().runTicks() == deathRunTicks + 72 && prototype.frame().losses == 1,
           "Death animation and respawn continue the original clock and count one loss");
    steps(prototype, 120);
    expect(prototype.frame().runTicks() == deathRunTicks + 192 && prototype.frame().losses == 1,
           "Waiting back on the start cannot stop or reset the clock");
    const auto newPrint = [&]
    {
        const auto prints = prototype.frame().grassTrail.samples();
        return !prints.empty() && prints.back().tick > lastPrint;
    };
    for (int i = 0; i < 120 && !newPrint(); ++i)
        prototype.step({{1, 0}, 25});
    expect(newPrint() && prototype.frame().grassTrail.samples().back().start,
           "The first print after the respawn must not connect to the pit");
}

void pitBevelChecks()
{
    // A ball that reaches the hole bevel before the board levels must roll into the hole, not hover.
    LevelDefinition lipLevel;
    lipLevel.layout.spawn = {-1.0f, 0};
    lipLevel.layout.holes.push_back({{1.5f, 0}, 0.90f});
    BoardSimulation board(lipLevel);
    for (int i = 0; i < 300 && !board.frame().fall &&
                    lipLevel.layout.holes[0].radius - glm::distance(glm::vec2(board.frame().ball.position),
                                                                    lipLevel.layout.holes[0].center) <=
                        .12f;
         ++i)
        board.step({{1, 0}, 20});
    expect(!board.frame().fall, "The ball should still be on the bevel when the board levels");
    steps(board, 120);
    expect(board.frame().fall.has_value(),
           "A ball on the hole bevel must roll into the hole even on a level board");
}

void offBoardChecks()
{
    // Throw the ball over the frame, then let it fall beside the board.
    BoardSimulation board(LevelDefinition{});
    const auto homeBall = board.frame().ball.position;
    for (int i = 0; i < 90; ++i)
        board.step({{}, 0, {-30, 0, -30}, i == 0 ? board.hopSpeed() : 0.f});
    expect(board.frame().ball.position.x > board.level().layout.halfSize.x + boardWallThickness &&
               board.frame().losses == 0,
           "The test throw must clear the outer frame");
    bool touchedLava = false;
    for (int i = 0; i < 2000 && !board.frame().respawns; ++i)
    {
        board.step({{}, 0});
        touchedLava |= board.frame().fall && board.frame().fall->intoLava;
    }
    expect(board.frame().losses == 1 && board.frame().respawns == 1 && !board.frame().fall && !touchedLava &&
               glm::distance(board.frame().ball.position, homeBall) < .01f,
           "A ball that leaves the board is lost once, touches no lava and respawns");
}
} // namespace vt::checks

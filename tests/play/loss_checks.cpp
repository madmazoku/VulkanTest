#include "play_checks.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void lavaFallChecks()
{
    auto largeLevel = makePrototypeLevel();
    largeLevel.start.y += .25f; // Approach the rim on a line that misses the center of the hole.
    BoardSimulation prototype(largeLevel);
    expect(largeLevel.halfSize == glm::vec2(8, 10), "The playable prototype uses the expanded board");
    const auto firstHole = largeLevel.holes.front();
    bool rolledOverLip = false;
    for (int i = 0; i < 300 && !prototype.frame().falling; ++i)
    {
        prototype.step({{1, 0}, 25});
        const auto& frame = prototype.frame();
        const float inset =
            firstHole.radius - glm::distance(glm::vec2(frame.ball.position), firstHole.center);
        rolledOverLip |= inset > .06f && !frame.falling && frame.ball.position.z < largeLevel.ball.radius;
    }
    const auto entry = prototype.frame().ball;
    const auto deathRunTicks = prototype.frame().runTicks();
    const auto firstDeparture = prototype.frame().runStartTick;
    expect(prototype.frame().losses == 1 && prototype.frame().respawns == 0 && firstDeparture,
           "Count the first loss immediately at lava contact");
    expect(rolledOverLip && prototype.frame().falling && entry.position.z < -largeLevel.ball.radius &&
               entry.velocity.z < 0,
           "Loss is confirmed only below the mouth after a continuous descent over the rim");
    expect(prototype.frame().lavaFlash > .9f && entry.position.z - largeLevel.ball.radius <= lavaHeight &&
               glm::distance(glm::vec2(prototype.frame().fallOrigin), firstHole.center) < firstHole.radius &&
               std::abs(prototype.frame().fallOrigin.z - largeLevel.ball.radius - lavaHeight) < .0001f,
           "Only a hit on the lava surface triggers the localized loss flash");
    steps(prototype, 8);
    expect(prototype.frame().falling && prototype.frame().ball.position.z < entry.position.z,
           "A confirmed loss continues along the simulated trajectory");
    steps(prototype, 22);
    expect(std::abs(prototype.frame().lavaFlash - .5f) < .0001f,
           "The impact is still active after 0.25 seconds");
    steps(prototype, 30);
    expect(prototype.frame().lavaFlash == 0.f && prototype.frame().falling,
           "The flash and heat pulse end before the camera leaves the pit");
    int waiting = 60;
    while (!prototype.frame().respawns && waiting < 145)
    {
        prototype.step({{}, 25});
        ++waiting;
    }
    expect(waiting == 72, "The respawn timer starts at lava contact and lasts exactly 0.6 seconds");
    const auto marks = prototype.frame().grassTrail.samples();
    expect(marks.size() > 1 && marks.back().start && marks.back().point == largeLevel.start,
           "Surviving prints must not connect the pit to the respawn point");
    expect(!prototype.frame().falling && prototype.frame().lavaFlash == 0.f &&
               prototype.frame().respawns == 1 &&
               prototype.frame().ball.position ==
                   glm::vec3(largeLevel.start,
                             prototype.mesh()->floorHeight(largeLevel.start) + largeLevel.ball.radius) &&
               glm::length(prototype.frame().ball.velocity) == 0 &&
               glm::length(prototype.frame().ball.angularVelocity) == 0,
           "The same layout respawns a stationary ball at its start");
    expect(prototype.frame().runStartTick == firstDeparture &&
               prototype.frame().runTicks() == deathRunTicks + 72 && prototype.frame().losses == 1,
           "Death animation and respawn continue the original clock and count one loss");
    steps(prototype, 120);
    expect(prototype.frame().runTicks() == deathRunTicks + 192 && prototype.frame().losses == 1,
           "Waiting back on the start cannot stop or reset the clock");
}

void pitBevelChecks()
{
    // A ball that reaches the hole bevel before the board levels must roll into the hole, not hover.
    LevelDefinition lipLevel;
    lipLevel.start = {-1.0f, 0};
    lipLevel.holes.push_back({{1.5f, 0}, 0.90f});
    BoardSimulation board(lipLevel);
    for (int i = 0; i < 300 && !board.frame().falling &&
                    lipLevel.holes[0].radius -
                            glm::distance(glm::vec2(board.frame().ball.position), lipLevel.holes[0].center) <=
                        .12f;
         ++i)
        board.step({{1, 0}, 20});
    expect(!board.frame().falling, "The ball should still be on the bevel when the board levels");
    steps(board, 120);
    expect(board.frame().falling, "A ball on the hole bevel must roll into the hole even on a level board");
}

void offBoardChecks()
{
    // Throw the ball over the frame, then let it fall beside the board.
    BoardSimulation board(LevelDefinition{});
    const auto homeBall = board.frame().ball.position;
    for (int i = 0; i < 90; ++i)
        board.step({{}, 0, {-30, 0, -30}, i == 0 ? board.hopSpeed() : 0.f});
    expect(board.frame().ball.position.x > board.level().halfSize.x + boardWallThickness &&
               board.frame().losses == 0,
           "The test throw must clear the outer frame");
    bool offBoardFlash = false;
    for (int i = 0; i < 2000 && !board.frame().respawns; ++i)
    {
        board.step({{}, 0});
        offBoardFlash |= board.frame().lavaFlash != 0.f;
    }
    expect(board.frame().losses == 1 && board.frame().respawns == 1 && !board.frame().falling &&
               !offBoardFlash && glm::distance(board.frame().ball.position, homeBall) < .01f,
           "A ball that leaves the board is lost once, skips the lava flash and respawns");
}
} // namespace vt::checks

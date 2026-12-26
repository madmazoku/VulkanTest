#include "play_checks.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void checkpointTimingChecks()
{
    LevelDefinition level;
    level.start = {0, 2.5f};
    level.checkpoints = {{{{0, 0}, .77f}, {{0, -2.25f}, .77f}}};
    BoardSimulation board(level);
    bool interrupted = false;
    for (std::size_t target : {0u, 1u, 0u})
    {
        const auto& pad = level.checkpoints[target];
        const auto& frame = board.frame();
        const auto previous = frame.activeCheckpoint;
        unsigned held = 0;
        for (int tick = 0; tick < 600 && frame.activeCheckpoint != target; ++tick)
        {
            // Interrupt the first attempt at exactly 75% and land back on the same pad.
            const bool jump = !interrupted && held == 3 * captureDurationTicks / 4;
            const glm::vec2 tilt =
                1.8f * (pad.center - glm::vec2(frame.ball.position)) - .85f * glm::vec2(frame.ball.velocity);
            board.step({tilt, 25.f, {}, jump ? board.hopSpeed() : 0.f});
            const bool inside =
                glm::distance(pad.center, glm::vec2(frame.ball.position)) < pad.captureRadius();
            if (jump)
            {
                interrupted = true;
                expect(inside && !frame.floorContact, "The jump must interrupt a grounded capture");
            }
            held = inside && frame.floorContact ? held + 1 : 0;
            if (held == captureDurationTicks)
            {
                expect(frame.activeCheckpoint == target && !frame.chargingCheckpoint &&
                           frame.checkpointHold == 0,
                       "Only the final consecutive tick activates the checkpoint and clears the timer");
                break;
            }
            expect(frame.activeCheckpoint == previous &&
                       (held ? frame.chargingCheckpoint == target : !frame.chargingCheckpoint) &&
                       std::abs(frame.checkpointHold - float(held) / captureDurationTicks) < 1e-6f,
                   "Every capture starts at one tick, advances linearly and resets on loss of contact");
        }
        expect(held == captureDurationTicks && frame.activeCheckpoint == target,
               "A first capture and a later return both require the full hold");
    }
    expect(interrupted, "The route exercises an interrupted attempt");
}

void checkpointPassingChecks()
{
    LevelDefinition level;
    level.start = {-2.3f, 0};
    level.checkpoints[0] = {{0, 0}, .16f};
    BoardSimulation board(level);
    bool chargedOnPass = false;
    for (int i = 0; i < 260 && board.frame().ball.position.x < 1.f; ++i)
    {
        board.step({{1, 0}, 25});
        chargedOnPass |= board.frame().checkpointHold > 0;
    }
    expect(chargedOnPass && !board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0 && board.frame().visitedCheckpointCount() == 0 &&
               board.level().checkpointCount() == 1,
           "Leaving a checkpoint before the hold completes clears its progress");
    for (int i = 0; i < 480 && !board.frame().chargingCheckpoint; ++i)
        board.step({{-1, 0}, 25});
    expect(board.frame().chargingCheckpoint == 0 && !board.frame().activeCheckpoint &&
               std::abs(board.frame().checkpointHold - 1.f / captureDurationTicks) < 1e-6f,
           "Returning after a fast pass starts with exactly one tick of progress");
}

void checkpointSwitchingChecks()
{
    LevelDefinition level;
    level.start = {-2.6f, 0};
    level.checkpoints[0] = {{-1.45f, 0}, .63f};
    level.checkpoints[1] = {{.05f, 0}, .84f};
    level.holes.push_back({{1.95f, 0}, .85f});
    BoardSimulation board(level);
    bool showedProgress = false;
    bool firstActive = false;
    for (int i = 0; i < 640 && !board.frame().falling; ++i)
    {
        board.step({{1, 0}, 16});
        const auto& frame = board.frame();
        showedProgress |= frame.chargingCheckpoint == 0 && frame.checkpointHold > 0 &&
                          frame.checkpointHold < 1 && !frame.activeCheckpoint;
        firstActive |=
            frame.activeCheckpoint == 0 && frame.visitedCheckpointCount() == 1 && frame.visitedCheckpoints[0];
    }
    expect(showedProgress && firstActive && board.frame().activeCheckpoint == 1 && board.frame().falling,
           "Checkpoint progress leads to activation and a later checkpoint replaces the first one");
    expect(board.frame().visitedCheckpointCount() == 2 && board.level().checkpointCount() == 2,
           "Switching checkpoints remembers both captured points and counts only distinct visits");
    const auto checkpointDeathTicks = board.frame().runTicks();
    expect(board.frame().losses == 1 && board.frame().respawns == 0,
           "A death after a checkpoint counts immediately too");
    for (int i = 0; i < 145 && !board.frame().respawns; ++i)
        board.step({{}, 25});
    expect(board.frame().respawns == 1 && board.frame().activeCheckpoint == 1 &&
               board.frame().ball.position == glm::vec3(level.checkpoints[1].center, level.ball.radius),
           "After the fall, the ball respawns at the most recently activated checkpoint");
    expect(board.frame().losses == 1 && board.frame().runTicks() == checkpointDeathTicks + 72,
           "Checkpoint respawn preserves the clock and accumulated losses");
    expect(board.frame().visitedCheckpointCount() == 2,
           "Checkpoint respawn preserves the visited checkpoints");
    bool reactivationProgress = false;
    for (int i = 0; i < 480 && board.frame().activeCheckpoint != 0; ++i)
    {
        board.step({{-1, 0}, 16});
        const auto& frame = board.frame();
        reactivationProgress |= frame.chargingCheckpoint == 0 && frame.checkpointHold > 0 &&
                                frame.checkpointHold < 1 && frame.activeCheckpoint == 1 &&
                                frame.visitedCheckpointCount() == 2;
    }
    expect(reactivationProgress && board.frame().activeCheckpoint == 0 &&
               board.frame().visitedCheckpointCount() == 2,
           "Reactivating a previously visited checkpoint changes the spawn without counting it twice");
    board.reset(level);
    expect(!board.frame().activeCheckpoint && !board.frame().chargingCheckpoint &&
               board.frame().checkpointHold == 0 && board.frame().visitedCheckpointCount() == 0,
           "A new run clears checkpoint selection and progress");
    expect(!board.frame().runStartTick && board.frame().runTicks() == 0 && board.frame().losses == 0,
           "Restart clears both run counters");
}
} // namespace vt::checks

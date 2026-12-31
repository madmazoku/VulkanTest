#include "play_checks.h"
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void checkpointTimingChecks()
{
    LevelDefinition level;
    level.layout.halfSize.y = 5.5f;
    level.layout.spawn = {0, 2.5f};
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(0, 0)),
                            std::make_shared<CheckpointAltar>(glm::vec2(0, -3.55f))};
    BoardSimulation board(level);
    bool interrupted = false;
    for (std::size_t target : {0u, 1u, 0u})
    {
        const auto pad = level.layout.objects[target]->holdRule()->zone;
        const auto& frame = board.frame();
        const auto previous = frame.respawnObject;
        unsigned held = 0;
        for (int tick = 0; tick < 600 && frame.respawnObject != target; ++tick)
        {
            // Interrupt the first attempt at exactly 75% and land back on the same pad.
            const bool jump = !interrupted && held == 3 * captureDurationTicks / 4;
            const glm::vec2 tilt = 1.8f * (pad.area.axis.a - glm::vec2(frame.ball.position)) -
                                   .85f * glm::vec2(frame.ball.velocity);
            board.step({tilt, 25.f, {}, jump ? board.hopSpeed() : 0.f});
            const bool inside = pad.contains(glm::vec2(frame.ball.position));
            if (jump)
            {
                interrupted = true;
                expect(inside && !frame.floorContact, "The jump must interrupt a grounded capture");
            }
            held = inside && frame.floorContact ? held + 1 : 0;
            if (held == captureDurationTicks)
            {
                expect(frame.respawnObject == target && !heldObject(frame),
                       "Only the final consecutive tick activates the checkpoint and clears the timer");
                break;
            }
            expect(frame.respawnObject == previous &&
                       (held ? heldObject(frame) == target : !heldObject(frame)) &&
                       std::abs(frame.objects[target].hold - float(held) / captureDurationTicks) < 1e-6f,
                   "Every capture starts at one tick, advances linearly and resets on loss of contact");
        }
        expect(held == captureDurationTicks && frame.respawnObject == target,
               "A first capture and a later return both require the full hold");
    }
    expect(interrupted, "The route exercises an interrupted attempt");
}

void checkpointPassingChecks()
{
    LevelDefinition level;
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    // Start near the edge of the pad and leave it at once.
    level.layout.spawn = {level.layout.objects[0]->holdRule()->zone.area.radius - .1f, 0};
    BoardSimulation board(level);
    expect(board.frame().objects[0].occupied && board.frame().objects[0].hold == 0,
           "A starting ball occupies the pad before advancing a hold timer");
    bool chargedOnPass = false;
    for (int i = 0; i < 260 && board.frame().ball.position.x < 1.f; ++i)
    {
        board.step({{1, 0}, 25, {-5, 0, 0}});
        chargedOnPass |= heldObject(board.frame()).has_value();
    }
    expect(chargedOnPass && !board.frame().respawnObject && !heldObject(board.frame()) &&
               board.frame().visitedCheckpointCount() == 0,
           "Leaving a checkpoint before the hold completes clears its progress");
    for (int i = 0; i < 480 && !heldObject(board.frame()); ++i)
        board.step({{-1, 0}, 25});
    expect(heldObject(board.frame()) == 0 && !board.frame().respawnObject &&
               std::abs(board.frame().objects[0].hold - 1.f / captureDurationTicks) < 1e-6f,
           "Returning after a fast pass starts with exactly one tick of progress");
}

void checkpointSwitchingChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {8, 5};
    level.layout.spawn = {-6, 0};
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(-3.5f, 0)),
                            std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    level.layout.areas.push_back(circularPit({3, 0}, .85f));
    const glm::vec2 first = level.layout.objects[0]->seat().center,
                    second = level.layout.objects[1]->seat().center;
    BoardSimulation board(level);
    bool showedProgress = false;
    for (int i = 0; i < 1200 && board.frame().respawnObject != 0; ++i)
    {
        steerTo(board, first);
        const auto& frame = board.frame();
        showedProgress |= heldObject(frame) == 0 && frame.objects[0].hold < 1 && !frame.respawnObject;
    }
    const bool firstActive = board.frame().respawnObject == 0 &&
                             board.frame().visitedCheckpointCount() == 1 && board.frame().objects[0].visited;
    for (int i = 0; i < 1200 && board.frame().respawnObject != 1; ++i)
        steerTo(board, second);
    for (int i = 0; i < 640 && !board.frame().fall; ++i)
        board.step({{1, 0}, 16});
    expect(showedProgress && firstActive && board.frame().respawnObject == 1 && board.frame().fall,
           "Checkpoint progress leads to activation and a later checkpoint replaces the first one");
    expectEqual(board.frame().visitedCheckpointCount(), 2,
                "Switching checkpoints remembers both captured points and counts only distinct visits");
    const auto checkpointDeathTicks = board.frame().runTicks();
    expect(board.frame().losses == 1 && board.frame().respawns == 0,
           "A death after a checkpoint counts immediately too");
    for (int i = 0; i < 145 && !board.frame().respawns; ++i)
        board.step({{}, 25});
    expect(board.frame().respawns == 1 && board.frame().respawnObject == 1 &&
               board.frame().ball.position ==
                   glm::vec3(second, board.mesh()->floorHeight(second) + ballRadius),
           "After the fall, the ball respawns at the most recently activated checkpoint");
    expect(board.frame().objects[1].occupied && board.frame().objects[1].hold == 0,
           "The respawn event already has coherent grounded occupancy");
    expect(board.frame().losses == 1 && board.frame().runTicks() == checkpointDeathTicks + 72,
           "Checkpoint respawn preserves the clock and accumulated losses");
    expectEqual(board.frame().visitedCheckpointCount(), 2,
                "Checkpoint respawn preserves the visited checkpoints");
    bool reactivationProgress = false;
    for (int i = 0; i < 1200 && board.frame().respawnObject != 0; ++i)
    {
        steerTo(board, first);
        const auto& frame = board.frame();
        reactivationProgress |= heldObject(frame) == 0 && frame.objects[0].hold < 1 &&
                                frame.respawnObject == 1 && frame.visitedCheckpointCount() == 2;
    }
    expect(reactivationProgress && board.frame().respawnObject == 0 &&
               board.frame().visitedCheckpointCount() == 2,
           "Reactivating a previously visited checkpoint changes the spawn without counting it twice");
    board.reset(level);
    expect(!board.frame().respawnObject && !heldObject(board.frame()) &&
               board.frame().visitedCheckpointCount() == 0,
           "A new run clears checkpoint selection and progress");
    expect(!board.frame().runStartTick && board.frame().runTicks() == 0 && board.frame().losses == 0,
           "Restart clears both run counters");
}
} // namespace vt::checks

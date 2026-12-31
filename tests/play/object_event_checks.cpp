#include "play_checks.h"
#include <glm/geometric.hpp>

namespace vt::checks
{
namespace
{
// Pushes the ball into the pit on the right and waits for its return.
bool loseBall(BoardSimulation& board)
{
    const auto respawns = board.frame().respawns;
    for (int i = 0; i < 1200 && board.frame().respawns == respawns; ++i)
        board.step({{1, 0}, 16});
    return board.frame().respawns == respawns + 1;
}

// A plate unknown to the simulation. It wins the game when the ball stays on it.
class WinningPlate : public BoardObject
{
  public:
    explicit WinningPlate(glm::vec2 center) : BoardObject(plateSeat(center), .6f) {}
    std::optional<HoldRule> holdRule() const override
    {
        return HoldRule{HoldZone::disc(seat().center, seat().radius), 5};
    }
    void onHold(RunControl& run) const override
    {
        run.finish();
    }

  private:
    static FloorSeat plateSeat(glm::vec2 center)
    {
        FloorSeat seat;
        seat.center = center;
        seat.radius = .6f;
        return seat;
    }
};
} // namespace

void respawnPointChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {8, 5};
    level.layout.areas.push_back(circularPit({3, 0}, 1.2f));
    level.layout.spawn = {-3, 0};
    BoardSimulation board(level);
    expect(!board.frame().respawnObject && glm::vec2(board.frame().ball.position) == level.layout.spawn,
           "Without a start altar the ball starts at the spawn point");
    expect(loseBall(board) && glm::vec2(board.frame().ball.position) == level.layout.spawn,
           "Without a start altar the ball returns to the spawn point");

    // The start is not the first object, and the spawn point no longer matters.
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(-6, 3)),
                            std::make_shared<StartAltar>(glm::vec2(-1, 0))};
    board.reset(level);
    const glm::vec2 start = level.layout.objects[1]->seat().center;
    expect(board.frame().respawnObject == 1 && glm::vec2(board.frame().ball.position) == start,
           "The start altar places the ball at the start of a run");
    expect(loseBall(board) && board.frame().respawnObject == 1 &&
               glm::vec2(board.frame().ball.position) == start,
           "Before the first checkpoint the ball returns to the start altar");
    expectEqual(board.frame().visitedCheckpointCount(), 0, "The start does not count as a checkpoint");
}

void customObjectChecks()
{
    class RemoteRespawn final : public BoardObject
    {
      public:
        RemoteRespawn() : BoardObject(FloorSeat{{100, 100}, 0, 1, {}}) {}
        void onRunStart(RunControl& run) const override
        {
            run.respawnHere();
        }
    };
    LevelDefinition safe;
    safe.layout.objects = {std::make_shared<RemoteRespawn>()};
    const BoardSimulation respawn(safe);
    expect(!respawn.frame().respawnObject && glm::vec2(respawn.frame().ball.position) == safe.layout.spawn,
           "An object outside the arena cannot replace the safe spawn point");

    LevelDefinition level;
    level.layout.spawn = {0, 0};
    level.layout.objects = {std::make_shared<WinningPlate>(glm::vec2(0, 0))};
    BoardSimulation board(level);
    StepEvents all;
    int waited = 0;
    for (; waited < 60 && !board.frame().finished; ++waited)
        all.append(board.step({}));
    expect(board.frame().objects[0].occupied && waited >= 5, "A new object waits for its own hold time");
    expect(board.frame().finished && all.count<RunFinished>() == 1,
           "A new object changes the run without any support from the simulation");
}

void runCopyChecks()
{
    LevelDefinition level;
    level.layout.spawn = {0, 0};
    level.layout.objects = {std::make_shared<CheckpointAltar>(glm::vec2(0, 0))};
    BoardSimulation board(level);
    BoardSimulation copy = board;
    steps(copy, 2 * captureDurationTicks);
    expect(copy.frame().respawnObject == 0 && copy.frame().objects[0].visited,
           "A copied run keeps receiving the events of its objects");
    expect(!board.frame().respawnObject && !board.frame().objects[0].visited && !heldObject(board.frame()),
           "The events of a copy do not reach the original run");
}
} // namespace vt::checks

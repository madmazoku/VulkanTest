#include "play_checks.h"
#include <algorithm>
#include <glm/geometric.hpp>
#include <memory>
#include <string>
#include <utility>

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

// Behaviours unknown to the simulation.
class WinOnStay final : public ObjectBehavior
{
  public:
    static constexpr unsigned wait = 5;
    void onSiteStay(RunControl& run, unsigned ticks) const override
    {
        if (ticks == wait)
            run.finish();
    }
};

class RespawnAnywhere final : public ObjectBehavior
{
  public:
    void onRunStart(RunControl& run) const override
    {
        run.respawnHere();
    }
};

// Writes down the events: e(nter), s(tay) and l(eave).
class EventLog final : public ObjectBehavior
{
  public:
    explicit EventLog(std::string& events) : events_(&events) {}
    void onSiteEnter(RunControl&) const override
    {
        *events_ += 'e';
    }
    void onSiteStay(RunControl&, unsigned ticks) const override
    {
        *events_ += 's';
        counted_ = ticks;
    }
    void onSiteLeave(RunControl&) const override
    {
        *events_ += 'l';
    }
    unsigned counted() const
    {
        return counted_;
    }

  private:
    std::string* events_;
    mutable unsigned counted_ = 0;
};

// A flat plate that notices the ball anywhere on it.
std::shared_ptr<const BoardObject> plate(glm::vec2 center, std::shared_ptr<const ObjectBehavior> behavior)
{
    constexpr float radius = .6f;
    return std::make_shared<const BoardObject>(ObjectDesign{.seat = roundSeat(center, radius),
                                                            .site = HoldZone::disc(center, radius),
                                                            .behavior = std::move(behavior)});
}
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
    level.layout.objects = {checkpointAltar(glm::vec2(-6, 3)), startAltar(glm::vec2(-1, 0))};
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
    LevelDefinition safe;
    safe.layout.objects = {std::make_shared<const BoardObject>(
        ObjectDesign{.seat = {{100, 100}}, .behavior = std::make_shared<RespawnAnywhere>()})};
    const BoardSimulation respawn(safe);
    expect(!respawn.frame().respawnObject && glm::vec2(respawn.frame().ball.position) == safe.layout.spawn,
           "An object outside the arena cannot replace the safe spawn point");

    LevelDefinition level;
    level.layout.spawn = {0, 0};
    level.layout.objects = {plate({0, 0}, std::make_shared<WinOnStay>())};
    BoardSimulation board(level);
    StepEvents all;
    int waited = 0;
    for (; waited < 60 && !board.frame().finished; ++waited)
        all.append(board.step({}));
    expect(board.frame().objects[0].occupied && waited >= int(WinOnStay::wait),
           "A new object waits for its own time");
    expect(board.frame().finished && all.count<RunFinished>() == 1,
           "A new object changes the run without any support from the simulation");
}

void siteEventChecks()
{
    std::string events;
    const auto log = std::make_shared<EventLog>(events);
    LevelDefinition level;
    level.layout.halfSize = {8, 5};
    level.layout.spawn = {-2, 0};
    level.layout.objects = {plate({0, 0}, log)};
    BoardSimulation board(level);
    steps(board, 20);
    expect(events.empty(), "Nothing happens while the ball is elsewhere");
    for (int i = 0; i < 600 && !events.ends_with('l'); ++i)
        board.step({{1, 0}, 16});
    const auto stays = std::ranges::count(events, 's');
    expect(stays > 1 && events == 'e' + std::string(std::size_t(stays), 's') + 'l' &&
               log->counted() == unsigned(stays),
           "The ball enters once, stays for every step and leaves once");
    expectEqual(board.frame().objects[0].siteTicks, 0u, "The count starts again after the ball has left");
}

void runCopyChecks()
{
    LevelDefinition level;
    level.layout.spawn = {0, 0};
    level.layout.objects = {checkpointAltar(glm::vec2(0, 0))};
    BoardSimulation board(level);
    BoardSimulation copy = board;
    steps(copy, 2 * captureDurationTicks);
    expect(copy.frame().respawnObject == 0 && copy.frame().objects[0].visited,
           "A copied run keeps receiving the events of its objects");
    expect(!board.frame().respawnObject && !board.frame().objects[0].visited && !heldObject(board.frame()),
           "The events of a copy do not reach the original run");
}
} // namespace vt::checks

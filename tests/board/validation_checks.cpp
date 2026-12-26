#include "board_checks.h"
#include <cmath>
#include <memory>
#include <stdexcept>

namespace vt::checks
{
namespace
{
// True when the simulation refuses a default level with this change.
template <typename Change> bool rejects(Change change)
{
    BoardSimulation board(LevelDefinition{});
    LevelDefinition invalid;
    change(invalid);
    try
    {
        board.reset(invalid);
    }
    catch (const std::invalid_argument&)
    {
        return true;
    }
    return false;
}

void wallAt(LevelDefinition& level, glm::vec2 p)
{
    auto maze = std::make_shared<MazeLayout>();
    maze->axes.push_back({p, p + glm::vec2(.25f, 0)});
    level.maze = maze;
}
} // namespace

void wallPlacementChecks()
{
    expect(rejects([](auto& l) { wallAt(l, {std::nanf(""), 0}); }),
           "Non-finite wall coordinates are rejected");
    expect(rejects([](auto& l) { wallAt(l, l.start); }), "The start must clear the wall foot");
    expect(rejects([](auto& l) { wallAt(l, l.goal); }), "The finish must clear the wall foot");
    expect(rejects(
               [](auto& l)
               {
                   l.checkpoints[0] = {{1, -2}, .5f};
                   wallAt(l, {1, -2});
               }),
           "An active checkpoint must clear the wall foot");
    expect(rejects(
               [](auto& l)
               {
                   l.holes = {{{0, 1}, .8f}};
                   wallAt(l, {0, 1});
               }),
           "The mouth of a shaft must clear the wall foot");
}

void throatChecks()
{
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .60f});
                   l.ball.radius = .55f;
               }),
           "A sphere larger than the throat must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .60f});
                   l.ball.radius = .5038f;
               }),
           "The sphere must clear the inscribed faces of the throat");

    auto narrowThroat = LevelDefinition{};
    narrowThroat.holes.push_back({{0, 0}, .60f});
    BoardSimulation board(narrowThroat);
    steps(board, 3);
    const auto savedMesh = board.mesh();
    const auto savedTick = board.frame().tick;
    auto tooLarge = narrowThroat.physicsSettings();
    tooLarge.ball.radius = .55f;
    bool applyRejected = false;
    try
    {
        board.restartWithPhysics(tooLarge);
    }
    catch (const std::invalid_argument&)
    {
        applyRejected = true;
    }
    expect(applyRejected && board.mesh() == savedMesh && board.frame().tick == savedTick &&
               board.level().ball.radius == narrowThroat.ball.radius,
           "Applying an oversized sphere preserves the current level and run");
}

void levelValueChecks()
{
    expect(rejects([](auto& l) { l.terrain.scale = 0; }), "Zero terrain wavelength is invalid");
    expect(rejects([](auto& l) { l.terrain.relief = 2.1f; }), "Out-of-range relief is rejected");
    expect(rejects([](auto& l) { l.ball.radius = 0; }), "A ball without radius must be rejected");
    expect(rejects([](auto& l) { l.ball.mass = -1; }), "A ball without mass must be rejected");
    expect(rejects([](auto& l) { l.ball.inertiaRatio = 0; }), "Zero inertia must be rejected");
    expect(rejects([](auto& l) { l.surfaces[0].restitution = 1.1f; }),
           "Unbounded restitution must be rejected");
    expect(rejects([](auto& l) { l.ball.material.slidingFriction = 1.0f; }),
           "Sliding friction above static friction must be rejected");
    expect(rejects([](auto& l) { l.ball.inertiaRatio = -1; }), "A negative inertia must be rejected");
    expect(rejects([](auto& l) { l.halfSize.x = l.ball.radius; }),
           "A board narrower than the ball must be rejected");
    expect(rejects([](auto& l) { l.startRadius = 0; }), "A start radius must be positive");
    expect(rejects([](auto& l) { l.goalRadius = std::nanf(""); }), "A non-finite goal must be rejected");
    expect(rejects([](auto& l) { l.ball.material.rollingResistance = -.1f; }),
           "Negative resistance must be rejected");
    expect(rejects([](auto& l) { l.holes.push_back({{0, 0}, -1}); }),
           "Negative hole radius must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.holes.push_back({{0, 0}, .6f});
                   l.holes.push_back({{.5f, 0}, .6f});
               }),
           "Overlapping openings must be rejected");
    expect(rejects([](auto& l) { l.holes.push_back({l.start, .5f}); }), "A hole cannot contain the spawn");
    expect(rejects([](auto& l) { l.goal = {l.halfSize.x, 0}; }),
           "A goal outside the board bounds must be rejected");
    expect(rejects([](auto& l) { l.checkpoints[0] = {l.goal, 0.5f}; }),
           "A checkpoint overlapping the goal must be rejected");
    expect(rejects(
               [](auto& l)
               {
                   l.checkpoints[0] = {{-1.0f, 0}, 0.6f};
                   l.checkpoints[1] = {{-0.5f, 0}, 0.6f};
               }),
           "Overlapping checkpoints must be rejected");
}

void startClampChecks()
{
    LevelDefinition level;
    level.start = {100, -100};
    BoardSimulation board(level);
    const auto limits = level.halfSize - level.ball.radius;
    expect(board.frame().ball.position.x == limits.x && board.frame().ball.position.y == -limits.y,
           "A start outside the board must be clamped to the playable area");
    expect(board.level().start == glm::vec2(limits.x, -limits.y),
           "The stored level must match the clamped start");
}
} // namespace vt::checks

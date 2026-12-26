#include "level/altar.h"
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
constexpr float summitRadius = .42f;      // In pad radii.
constexpr float goalCenterFactor = 0.28f; // The part of the goal radius where the ball must settle.
constexpr float goalSettleSpeed = 0.16f;
constexpr unsigned goalSettleTicks = 48; // 0.4 seconds at 120 Hz.
constexpr unsigned checkpointTicks = 36; // 0.3 seconds at 120 Hz.

// The pad radius also sets the scale of the carving. Reserve its complete
// silhouette, including the tips of the four projecting stones (tools/bake_turf.py).
constexpr float arrowReach = 1.84f;     // In pad radii.
constexpr float goalArrowReach = 1.73f; // The goal's arrows face inward and have shorter tails.

// Both altar shapes end inside the level stone rim, so their edges are flat.
class Hill : public SeatShape
{
  public:
    Hill(float radius, float rise) : radius_(radius), rise_(rise) {}
    float height(glm::vec2 offset) const override
    {
        return rise_ * (1 - glm::smoothstep(summitRadius, 1.f, glm::length(offset) / radius_));
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {};
    }
    // Keep an extra station near the outer lip where the slope flattens out.
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {summitRadius, .50f, .64f, .80f, .94f, 1.f};
        return radii;
    }

  private:
    float radius_, rise_;
};

class Cup : public SeatShape
{
  public:
    Cup(float radius, float depth) : radius_(radius), depth_(depth) {}
    float height(glm::vec2 offset) const override
    {
        const float distance = glm::length(offset) / radius_;
        const float bowl = glm::max(0.f, 1.f - distance * distance);
        return -(depth_ * bowl * bowl);
    }
    SeatEdge edge(glm::vec2) const override
    {
        return {};
    }
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {.16f, .35f, .55f, .74f, .90f, .97f, 1.f};
        return radii;
    }

  private:
    float radius_, depth_;
};

FloorSeat startSeat(glm::vec2 center, float radius, float hillHeight)
{
    FloorSeat seat;
    seat.center = center;
    seat.radius = radius;
    seat.rim = 1.115f;
    seat.levelledRadius = summitRadius;
    if (hillHeight > 0)
        seat.shape = std::make_shared<Hill>(radius, hillHeight);
    return seat;
}

FloorSeat goalSeat(glm::vec2 center, float radius, float cupDepth)
{
    FloorSeat seat;
    seat.center = center;
    seat.radius = radius;
    seat.rim = 1.205f; // Wider than on the other altars.
    if (cupDepth > 0)
    {
        seat.shape = std::make_shared<Cup>(radius, cupDepth);
        seat.centerMaterial = BoardMaterial::Cup;
        seat.centerMaterialRadius = cupMaterialRadiusFactor;
    }
    return seat;
}

FloorSeat checkpointSeat(const BoardCheckpoint& pad)
{
    FloorSeat seat;
    seat.center = pad.center;
    seat.radius = pad.radius;
    return seat;
}
} // namespace

StartAltar::StartAltar(glm::vec2 center, float radius, float hillHeight)
    : BoardObject(startSeat(center, radius, hillHeight), arrowReach * radius)
{
}

GoalAltar::GoalAltar(glm::vec2 center, float radius, float cupDepth)
    : BoardObject(goalSeat(center, radius, cupDepth), goalArrowReach * radius)
{
}

std::optional<HoldRule> GoalAltar::holdRule() const
{
    return HoldRule{{seat().center, seat().radius * goalCenterFactor, goalSettleSpeed}, goalSettleTicks};
}

CheckpointAltar::CheckpointAltar(std::size_t index, const BoardCheckpoint& pad)
    : BoardObject(checkpointSeat(pad), arrowReach * pad.radius), index_(index), pad_(pad)
{
}

std::optional<HoldRule> CheckpointAltar::holdRule() const
{
    return HoldRule{{pad_.center, pad_.captureRadius()}, checkpointTicks};
}

BoardObjects LevelLayout::objects() const
{
    BoardObjects objects;
    if (startRadius > 0)
        objects.push_back(std::make_shared<StartAltar>(start, startRadius, startHeight));
    if (goalRadius > 0)
        objects.push_back(std::make_shared<GoalAltar>(goal, goalRadius, goalDepth));
    for (std::size_t i = 0; i < checkpoints.size(); ++i)
        if (checkpoints[i].radius > 0)
            objects.push_back(std::make_shared<CheckpointAltar>(i, checkpoints[i]));
    return objects;
}
} // namespace vt

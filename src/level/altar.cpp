#include "level/altar.h"
#include "level/board_error.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
namespace
{
constexpr float summitRadius = .42f; // In pad radii.
constexpr float goalSettleSpeed = 0.16f;
constexpr unsigned goalSettleTicks = 4 * boardTicksPerSecond / 10; // 0.4 seconds.
constexpr unsigned checkpointTicks = 3 * boardTicksPerSecond / 10; // 0.3 seconds.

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
    HeightRange heights() const override
    {
        return {0, rise_};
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
    HeightRange heights() const override
    {
        return {-depth_, 0};
    }
    std::span<const float> rings() const override
    {
        static constexpr float radii[] = {.16f, .35f, .55f, .74f, .90f, .97f, 1.f};
        return radii;
    }

  private:
    float radius_, depth_;
};

float checkedAltarRadius(float radius)
{
    if (!std::isfinite(radius) || radius <= 0)
        throw BoardError("An altar needs a positive finite radius");
    return radius;
}

FloorSeat startSeat(glm::vec2 center, float radius, float hillHeight)
{
    FloorSeat seat;
    seat.center = center;
    seat.radius = checkedAltarRadius(radius);
    seat.rim = gpu::startRimRadius;
    if (!std::isfinite(hillHeight) || hillHeight < 0)
        throw BoardError("The start hill height must be finite and nonnegative");
    if (hillHeight > 0)
        seat.shape = std::make_shared<Hill>(radius, hillHeight);
    return seat;
}

FloorSeat goalSeat(glm::vec2 center, float radius, float cupDepth)
{
    FloorSeat seat;
    seat.center = center;
    seat.radius = checkedAltarRadius(radius);
    seat.rim = gpu::goalRimRadius;
    if (!std::isfinite(cupDepth) || cupDepth < 0)
        throw BoardError("The goal cup depth must be finite and nonnegative");
    if (cupDepth > 0)
        seat.shape = std::make_shared<Cup>(radius, cupDepth);
    return seat;
}

FloorSeat checkpointSeat(glm::vec2 center, float radius)
{
    FloorSeat seat;
    seat.center = center;
    seat.radius = checkedAltarRadius(radius);
    seat.rim = gpu::checkpointRimRadius;
    return seat;
}

// The slab and its four arrows, in pad radii. tools/bake_turf.py draws the same outline in detail.
struct StoneOutline
{
    float rim;
    float arrowTip;
    float arrowHalfWidth; // Of the head. The arrow is taken to be this wide all along.
};
constexpr StoneOutline startStone{gpu::startRimRadius, gpu::startArrowTip, gpu::startArrowHalfWidth};
constexpr StoneOutline goalStone{gpu::goalRimRadius, gpu::goalArrowTip, gpu::goalArrowHalfWidth};
constexpr StoneOutline checkpointStone{gpu::checkpointRimRadius, gpu::checkpointArrowTip,
                                       gpu::checkpointArrowHalfWidth};

std::vector<ObjectPart> stoneParts(glm::vec2 center, float radius, const StoneOutline& outline)
{
    std::vector<ObjectPart> parts{
        {FloorArea::disc(center, outline.rim * radius), BoardMaterial::Stone, true}};
    const float reach = (outline.arrowTip - outline.arrowHalfWidth) * radius;
    for (const auto direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
        parts.push_back({{{center, center + direction * reach}, outline.arrowHalfWidth * radius},
                         BoardMaterial::Stone,
                         true});
    return parts;
}

std::vector<ObjectPart> goalParts(glm::vec2 center, float radius, float cupDepth)
{
    auto parts = stoneParts(center, radius, goalStone);
    if (cupDepth > 0)
        parts.push_back({FloorArea::disc(center, gpu::goalChannelRadius * radius), BoardMaterial::Cup, true});
    return parts;
}
} // namespace

StartAltar::StartAltar(glm::vec2 center, float radius, float hillHeight)
    : BoardObject(startSeat(center, radius, hillHeight), gpu::startArrowReach * radius,
                  stoneParts(center, radius, startStone))
{
}

void StartAltar::onRunStart(RunControl& run) const
{
    run.respawnHere();
}

GoalAltar::GoalAltar(glm::vec2 center, float radius, float cupDepth)
    : BoardObject(goalSeat(center, radius, cupDepth), gpu::goalArrowReach * radius,
                  goalParts(center, radius, cupDepth))
{
}

const ObjectPart* GoalAltar::cup() const
{
    return seat().shape ? &parts().back() : nullptr;
}

std::optional<HoldRule> GoalAltar::holdRule() const
{
    return HoldRule{HoldZone::disc(seat().center, seat().radius * gpu::goalSettleRadius, goalSettleSpeed),
                    goalSettleTicks};
}

void GoalAltar::onHold(RunControl& run) const
{
    run.finish();
}

CheckpointAltar::CheckpointAltar(glm::vec2 center, float radius)
    : BoardObject(checkpointSeat(center, radius), gpu::checkpointArrowReach * radius,
                  stoneParts(center, radius, checkpointStone))
{
}

std::optional<HoldRule> CheckpointAltar::holdRule() const
{
    return HoldRule{HoldZone::disc(seat().center, seat().radius * gpu::checkpointChannelRadius),
                    checkpointTicks};
}

void CheckpointAltar::onHold(RunControl& run) const
{
    run.captureCheckpoint();
    run.respawnHere();
}

StartPlace startPlace(const LevelLayout& level)
{
    if (const auto* altar = firstOf<StartAltar>(level.objects))
        return {altar->seat().center, altar->seat().radius};
    return {level.spawn, ballRadius};
}
} // namespace vt

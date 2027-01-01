#include "level/altar.h"
#include "altar_outline.h"
#include "level/board_error.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <span>
#include <utility>
#include <vector>

namespace vt
{
namespace
{
constexpr float summitRadius = .42f; // In pad radii.
constexpr float goalSettleSpeed = 0.16f;
constexpr unsigned goalSettleTicks = 4 * boardTicksPerSecond / 10; // 0.4 seconds.
constexpr unsigned checkpointTicks = 3 * boardTicksPerSecond / 10; // 0.3 seconds.
constexpr float freeMargin = .42f; // The room a layout leaves around the arrows, in pad radii.

// Both altar shapes end before the outer edge of the level platform.
class Hill : public SeatShape
{
  public:
    // Keep an extra station near the outer lip where the slope flattens out.
    static constexpr float rings[] = {summitRadius, .50f, .64f, .80f, .94f, 1.f}; // In pad radii.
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

  private:
    float radius_, rise_;
};

class Cup : public SeatShape
{
  public:
    static constexpr float rings[] = {.16f, .35f, .55f, .74f, .90f, .97f, 1.f}; // In pad radii.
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

  private:
    float radius_, depth_;
};

float checkedAltarRadius(float radius)
{
    if (!std::isfinite(radius) || radius <= 0)
        throw BoardError("An altar needs a positive finite radius");
    return radius;
}

// From the centre to the tips of the arrows, in pad radii.
constexpr float arrowReach(AltarKind kind)
{
    switch (kind)
    {
    case AltarKind::Start:
        return gpu::startArrowReach;
    case AltarKind::Goal:
        return gpu::goalArrowReach;
    case AltarKind::Checkpoint:
        break;
    }
    return gpu::checkpointArrowReach;
}

// The rings are in pad radii.
FloorSeat altarSeat(AltarKind kind, glm::vec2 center, float radius,
                    std::shared_ptr<const SeatShape> shape = {}, std::span<const float> rings = {})
{
    std::vector<float> radii(rings.begin(), rings.end());
    for (auto& ring : radii)
        ring *= radius;
    return roundSeat(center, arrowReach(kind) * radius, std::move(shape), radii);
}

FloorSeat startSeat(glm::vec2 center, float radius, float hillHeight)
{
    radius = checkedAltarRadius(radius);
    if (!std::isfinite(hillHeight) || hillHeight < 0)
        throw BoardError("The start hill height must be finite and nonnegative");
    if (hillHeight > 0)
        return altarSeat(AltarKind::Start, center, radius, std::make_shared<Hill>(radius, hillHeight),
                         Hill::rings);
    return altarSeat(AltarKind::Start, center, radius);
}

FloorSeat goalSeat(glm::vec2 center, float radius, float cupDepth)
{
    radius = checkedAltarRadius(radius);
    if (!std::isfinite(cupDepth) || cupDepth < 0)
        throw BoardError("The goal cup depth must be finite and nonnegative");
    if (cupDepth > 0)
        return altarSeat(AltarKind::Goal, center, radius, std::make_shared<Cup>(radius, cupDepth),
                         Cup::rings);
    return altarSeat(AltarKind::Goal, center, radius);
}

// Same base-level, linear-filtered normalized coordinates and zero level as altarEdge() in GLSL.
bool carvedStone(AltarKind kind, glm::vec2 offset)
{
    constexpr int side = altar_texture::side;
    const auto position = (offset / gpu::altarSpan + .5f) * float(side) - .5f;
    const auto lo = glm::ivec2(glm::floor(position));
    const auto weight = position - glm::vec2(lo);
    if (lo.x < 0 || lo.y < 0 || lo.x + 1 >= side || lo.y + 1 >= side)
        return false;
    const auto at = [&](int x, int y)
    {
        const auto pixel = altar_texture::pixels[y * side + x];
        return float((pixel >> (8 * static_cast<unsigned>(kind))) & 255u);
    };
    const float bottom = glm::mix(at(lo.x, lo.y), at(lo.x + 1, lo.y), weight.x);
    const float top = glm::mix(at(lo.x, lo.y + 1), at(lo.x + 1, lo.y + 1), weight.x);
    return glm::mix(bottom, top, weight.y) >= 128.f;
}
} // namespace

Altar::Altar(FloorSeat seat, float radius, AltarKind kind)
    : BoardObject(std::move(seat), (arrowReach(kind) + freeMargin) * radius), kind_(kind), radius_(radius)
{
    if (kind == AltarKind::Goal && this->seat().shape)
        cup_ = ObjectPart{FloorArea::disc(this->seat().center, gpu::goalChannelRadius * radius),
                          BoardMaterial::Cup};
}

std::optional<BoardMaterial> Altar::materialAt(glm::vec2 point) const
{
    const auto offset = (point - seat().center) / radius_;
    if (glm::length(offset) >= arrowReach(kind_) || !carvedStone(kind_, offset))
        return {};
    return cup_ && cup_->area.contains(point) ? BoardMaterial::Cup : BoardMaterial::Stone;
}

bool Altar::occupies(glm::vec2 point) const
{
    return glm::distance(point, seat().center) < radius_;
}

StartAltar::StartAltar(glm::vec2 center, float radius, float hillHeight)
    : Altar(startSeat(center, radius, hillHeight), radius, AltarKind::Start)
{
}

void StartAltar::onRunStart(RunControl& run) const
{
    if (!run.respawnHere())
        throw BoardError("The start altar has no safe respawn point");
}

GoalAltar::GoalAltar(glm::vec2 center, float radius, float cupDepth)
    : Altar(goalSeat(center, radius, cupDepth), radius, AltarKind::Goal)
{
}

std::optional<HoldRule> GoalAltar::holdRule() const
{
    return HoldRule{HoldZone::disc(seat().center, radius() * gpu::goalSettleRadius, goalSettleSpeed),
                    goalSettleTicks};
}

void GoalAltar::onHold(RunControl& run) const
{
    run.finish();
}

CheckpointAltar::CheckpointAltar(glm::vec2 center, float radius)
    : Altar(altarSeat(AltarKind::Checkpoint, center, checkedAltarRadius(radius)), radius,
            AltarKind::Checkpoint)
{
}

std::optional<HoldRule> CheckpointAltar::holdRule() const
{
    return HoldRule{HoldZone::disc(seat().center, radius() * gpu::checkpointChannelRadius), checkpointTicks};
}

void CheckpointAltar::onHold(RunControl& run) const
{
    if (run.respawnHere())
        run.captureCheckpoint();
}

StartPlace startPlace(const LevelLayout& level)
{
    for (const auto& object : level.objects)
        if (const auto* altar = dynamic_cast<const Altar*>(object.get());
            altar && altar->kind() == AltarKind::Start)
            return {altar->seat().center, altar->radius()};
    return {level.spawn, ballRadius};
}
} // namespace vt

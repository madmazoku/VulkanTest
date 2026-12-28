#include "level/altar.h"
#include "altar_outline.h"
#include "level/board_error.h"
#include <array>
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

// The conservative footprint is independent of the exact baked artwork. The
// material query below uses its signed distance field, including the arrow gaps.
struct StoneOutline
{
    float rim;
    float arrowTip;
    float arrowHalfWidth;
    float reach;
};
constexpr std::array stoneOutlines{
    StoneOutline{gpu::startRimRadius, gpu::startArrowTip, gpu::startArrowHalfWidth, gpu::startArrowReach},
    StoneOutline{gpu::goalRimRadius, gpu::goalArrowTip, gpu::goalArrowHalfWidth, gpu::goalArrowReach},
    StoneOutline{gpu::checkpointRimRadius, gpu::checkpointArrowTip, gpu::checkpointArrowHalfWidth,
                 gpu::checkpointArrowReach}};
static_assert(gpu::startArtwork == 0 && gpu::goalArtwork == 1 && gpu::checkpointArtwork == 2);

const StoneOutline& outlineFor(AltarKind kind)
{
    return stoneOutlines.at(static_cast<std::size_t>(kind));
}

std::vector<FloorArea> stoneFootprint(const FloorSeat& seat, AltarKind kind)
{
    const auto& outline = outlineFor(kind);
    std::vector<FloorArea> parts{FloorArea::disc(seat.center, outline.rim * seat.radius)};
    const float reach = (outline.arrowTip - outline.arrowHalfWidth) * seat.radius;
    for (const auto direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
        parts.push_back(
            {{seat.center, seat.center + direction * reach}, outline.arrowHalfWidth * seat.radius});
    return parts;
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

Altar::Altar(FloorSeat seat, AltarKind kind)
    : BoardObject(seat, outlineFor(kind).reach * seat.radius, {}, stoneFootprint(seat, kind)), kind_(kind)
{
    if (kind == AltarKind::Goal && seat.shape)
        cup_ = ObjectPart{FloorArea::disc(seat.center, gpu::goalChannelRadius * seat.radius),
                          BoardMaterial::Cup};
}

std::optional<BoardMaterial> Altar::materialAt(glm::vec2 point) const
{
    const auto offset = point - seat().center;
    if (glm::length(offset) >= outerRadius() || !carvedStone(kind_, offset / seat().radius))
        return {};
    return cup_ && cup_->area.contains(point) ? BoardMaterial::Cup : BoardMaterial::Stone;
}

StartAltar::StartAltar(glm::vec2 center, float radius, float hillHeight)
    : Altar(startSeat(center, radius, hillHeight), AltarKind::Start)
{
}

void StartAltar::onRunStart(RunControl& run) const
{
    if (!run.respawnHere())
        throw BoardError("The start altar has no safe respawn point");
}

GoalAltar::GoalAltar(glm::vec2 center, float radius, float cupDepth)
    : Altar(goalSeat(center, radius, cupDepth), AltarKind::Goal)
{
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
    : Altar(checkpointSeat(center, radius), AltarKind::Checkpoint)
{
}

std::optional<HoldRule> CheckpointAltar::holdRule() const
{
    return HoldRule{HoldZone::disc(seat().center, seat().radius * gpu::checkpointChannelRadius),
                    checkpointTicks};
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
            return {altar->seat().center, altar->seat().radius};
    return {level.spawn, ballRadius};
}
} // namespace vt

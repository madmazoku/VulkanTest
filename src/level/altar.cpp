#include "level/altar.h"
#include "level/board_error.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace vt
{
namespace
{
constexpr float summitRadius = .42f; // In pad radii.
constexpr float goalSettleSpeed = 0.16f;
constexpr float goalSettleSeconds = .4f, checkpointSeconds = .3f;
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

// A round slab up to the tips of the arrows. The rings are in pad radii.
ObjectDesign altarDesign(AltarArtwork altar, glm::vec2 center, std::shared_ptr<const SeatShape> shape = {},
                         std::span<const float> rings = {})
{
    std::vector<float> radii(rings.begin(), rings.end());
    for (auto& ring : radii)
        ring *= altar.radius;
    ObjectDesign design;
    design.seat = roundSeat(center, altar.reach(), std::move(shape), radii);
    design.altar = altar;
    design.pad = FloorArea::disc(center, altar.radius);
    design.roomRadius = altar.reach() + freeMargin * altar.radius;
    return design;
}

std::shared_ptr<const BoardObject> build(ObjectDesign design)
{
    return std::make_shared<const BoardObject>(std::move(design));
}
} // namespace

std::shared_ptr<const BoardObject> startAltar(glm::vec2 center, float radius, float hillHeight)
{
    const AltarArtwork altar{AltarKind::Start, checkedAltarRadius(radius)};
    if (!std::isfinite(hillHeight) || hillHeight < 0)
        throw BoardError("The start hill height must be finite and nonnegative");
    auto design = hillHeight > 0
                      ? altarDesign(altar, center, std::make_shared<Hill>(radius, hillHeight), Hill::rings)
                      : altarDesign(altar, center);
    design.behavior = startBehavior();
    return build(std::move(design));
}

std::shared_ptr<const BoardObject> goalAltar(glm::vec2 center, float radius, float cupDepth)
{
    const AltarArtwork altar{AltarKind::Goal, checkedAltarRadius(radius), cupDepth > 0};
    if (!std::isfinite(cupDepth) || cupDepth < 0)
        throw BoardError("The goal cup depth must be finite and nonnegative");
    auto design = cupDepth > 0
                      ? altarDesign(altar, center, std::make_shared<Cup>(radius, cupDepth), Cup::rings)
                      : altarDesign(altar, center);
    design.site = FloorArea::disc(center, radius * gpu::goalSettleRadius);
    design.behavior = finishBehavior(goalSettleSeconds, goalSettleSpeed);
    return build(std::move(design));
}

std::shared_ptr<const BoardObject> checkpointAltar(glm::vec2 center, float radius)
{
    auto design = altarDesign({AltarKind::Checkpoint, checkedAltarRadius(radius)}, center);
    design.site = FloorArea::disc(center, radius * gpu::checkpointChannelRadius);
    design.behavior = checkpointBehavior(checkpointSeconds);
    return build(std::move(design));
}

std::vector<const BoardObject*> altarsOf(const BoardObjects& objects)
{
    std::vector<const BoardObject*> result;
    for (const auto& object : objects)
        if (object && object->altar())
            result.push_back(object.get());
    return result;
}

std::vector<const BoardObject*> altarsOf(const BoardObjects& objects, AltarKind kind)
{
    auto result = altarsOf(objects);
    std::erase_if(result, [kind](const BoardObject* object) { return object->altar()->kind != kind; });
    return result;
}

const BoardObject* findAltar(const BoardObjects& objects, AltarKind kind)
{
    const auto altars = altarsOf(objects, kind);
    return altars.empty() ? nullptr : altars.front();
}

std::vector<std::size_t> altarIndices(const BoardObjects& objects, AltarKind kind)
{
    std::vector<std::size_t> result;
    for (std::size_t i = 0; i < objects.size(); ++i)
        if (objects[i] && objects[i]->altar() && objects[i]->altar()->kind == kind)
            result.push_back(i);
    return result;
}

StartPlace startPlace(const LevelLayout& level)
{
    for (const auto& object : level.objects)
        if (object && object->behavior() && object->behavior()->startsRun())
            return {object->seat().center,
                    object->pad().value_or(FloorArea::disc(object->seat().center, ballRadius))};
    return {level.spawn, FloorArea::disc(level.spawn, ballRadius)};
}
} // namespace vt

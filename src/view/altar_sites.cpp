#include "view/altar_sites.h"
#include "level/altar.h"
#include "level/board_error.h"
#include "play/hold_trigger.h"
#include "shared/altar_colors.h"
#include <algorithm>
#include <glm/common.hpp>

namespace vt
{
namespace
{
constexpr std::size_t maxCheckpoints = gpu::altarSiteCount - gpu::firstCheckpointSite;

AltarVisual placed(const BoardObject& altar)
{
    return {.center = altar.seat().center, .radius = altar.seat().radius};
}

AltarVisual startVisual(const BoardObject& start, bool active)
{
    auto visual = placed(start);
    visual.tint = gpu::startColor;
    visual.highlight = active ? 1.f : 0.f;
    return visual;
}

AltarVisual goalVisual(const BoardObject& goal, const ObjectState& state, bool finished)
{
    auto visual = placed(goal);
    visual.tint = finished ? gpu::finishedGoalColor : gpu::goalColor;
    visual.progress = state.hold;
    visual.capture = finished         ? gpu::altarCaptureComplete
                     : state.occupied ? gpu::altarCaptureHolding
                                      : gpu::altarCaptureIdle;
    visual.beaconProgress = finished || state.occupied ? 1.f : 0.f;
    return visual;
}

AltarVisual checkpointVisual(const BoardObject& checkpoint, const ObjectState& state, bool active,
                             const WorldFrame& world)
{
    const auto rule = checkpoint.holdRule();
    const bool inZone = state.hold > 0 || (rule && ballInZone(rule->zone, world));
    auto visual = placed(checkpoint);
    visual.tint = active ? gpu::activeCheckpointColor : gpu::checkpointColor;
    visual.progress = active ? 1.f : state.hold;
    visual.highlight = state.visited ? 1.f : 0.f;
    visual.capture = inZone ? gpu::altarCaptureHolding : gpu::altarCaptureIdle;
    visual.beaconProgress = visual.progress;
    return visual;
}
} // namespace

AltarLayout::AltarLayout(const BoardObjects& objects, std::optional<std::uint32_t> seed)
    : checkpoints_(indicesOf<CheckpointAltar>(objects)), runes_(altarRunePhrases(seed))
{
    if (checkpoints_.size() > maxCheckpoints)
        throw BoardError("Too many checkpoints to draw");
    if (const auto starts = indicesOf<StartAltar>(objects); !starts.empty())
        start_ = starts.front();
    if (const auto goals = indicesOf<GoalAltar>(objects); !goals.empty())
        goal_ = goals.front();
    if (const auto* goal = firstOf<GoalAltar>(objects); goal && goal->cup())
        cup_ = *goal->cup();
}

AltarVisuals AltarLayout::visuals(const BoardObjects& objects, const WorldFrame& world) const
{
    // An altar without a state in this world is not drawn.
    const auto shown = [&](std::size_t object)
    { return object < objects.size() && object < world.objects.size() && objects[object]; };

    AltarVisuals result{};
    if (start_ && shown(*start_))
        result[gpu::startSite] = startVisual(*objects[*start_], world.respawnObject == *start_);
    if (goal_ && shown(*goal_))
        result[gpu::goalSite] = goalVisual(*objects[*goal_], world.objects[*goal_], world.finished);
    for (std::size_t i = 0; i < checkpoints_.size(); ++i)
        if (const auto object = checkpoints_[i]; shown(object))
            result[gpu::firstCheckpointSite + i] = checkpointVisual(*objects[object], world.objects[object],
                                                                    world.respawnObject == object, world);
    return result;
}

float beaconHeight(float available, float progress)
{
    if (available <= 0.f)
        return 0.f;
    const float clearance = glm::mix(.75f, .25f, progress) * std::min(.4f, available);
    return available - clearance;
}
} // namespace vt

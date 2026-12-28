#include "view/altar_sites.h"
#include "level/altar.h"
#include "play/hold_trigger.h"
#include "shared/altar_colors.h"
#include <algorithm>
#include <glm/common.hpp>

namespace vt
{
AltarLayout::AltarLayout(const BoardObjects& objects, std::optional<std::uint32_t> seed)
    : runes_(altarRunePhrases(seed))
{
    std::array<std::optional<std::size_t>, gpu::altarSiteCount> indices{};
    for (std::size_t object = 0; object < objects.size(); ++object)
    {
        const auto* value = objects[object].get();
        if (dynamic_cast<const StartAltar*>(value) && !indices[gpu::startSite])
            indices[gpu::startSite] = object;
        else if (const auto* finish = dynamic_cast<const GoalAltar*>(value); finish && !goal_)
        {
            indices[gpu::goalSite] = goal_ = object;
            if (const auto* bottom = finish->cup())
                cup_ = *bottom;
        }
        else if (dynamic_cast<const CheckpointAltar*>(value))
        {
            const auto site = gpu::firstCheckpointSite + checkpointCount_++;
            if (site < indices.size())
                indices[site] = object;
        }
    }
    for (std::size_t site = 0; site < indices.size(); ++site)
        if (indices[site])
            sites_[count_++] = {site, *indices[site]};
}

AltarVisuals AltarLayout::visuals(const BoardObjects& objects, const WorldFrame& world) const
{
    AltarVisuals result{};
    for (const auto& [site, object] : sites())
    {
        if (object >= objects.size() || object >= world.objects.size() || !objects[object])
            continue;
        const auto& source = *objects[object];
        const auto& state = world.objects[object];
        const bool active = world.respawnObject == object;
        AltarVisual visual{.center = source.seat().center, .radius = source.seat().radius};
        if (site == gpu::startSite)
        {
            visual.tint = gpu::startColor;
            visual.highlight = active ? 1.f : 0.f;
        }
        else if (site == gpu::goalSite)
        {
            visual.tint = world.finished ? gpu::finishedGoalColor : gpu::goalColor;
            visual.progress = state.hold;
            visual.capture = world.finished   ? gpu::altarCaptureComplete
                             : state.occupied ? gpu::altarCaptureHolding
                                              : gpu::altarCaptureIdle;
            visual.beaconProgress = world.finished || state.occupied ? 1.f : 0.f;
        }
        else
        {
            const auto rule = source.holdRule();
            const bool inZone = state.hold > 0 || (rule && ballInZone(rule->zone, world));
            visual.tint = active ? gpu::activeCheckpointColor : gpu::checkpointColor;
            visual.progress = active ? 1.f : state.hold;
            visual.highlight = state.visited ? 1.f : 0.f;
            visual.capture = inZone ? gpu::altarCaptureHolding : gpu::altarCaptureIdle;
            visual.beaconProgress = visual.progress;
        }
        result[site] = visual;
    }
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

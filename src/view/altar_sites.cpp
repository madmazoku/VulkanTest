#include "view/altar_sites.h"
#include "level/altar.h"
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

float beaconHeight(float available, float progress)
{
    if (available <= 0.f)
        return 0.f;
    const float clearance = glm::mix(.75f, .25f, progress) * std::min(.4f, available);
    return available - clearance;
}
} // namespace vt

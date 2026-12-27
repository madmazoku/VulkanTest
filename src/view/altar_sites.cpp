#include "view/altar_sites.h"
#include "level/altar.h"

namespace vt
{
std::vector<AltarSite> altarSites(const BoardObjects& objects)
{
    std::vector<AltarSite> result;
    const auto starts = indicesOf<StartAltar>(objects), goals = indicesOf<GoalAltar>(objects);
    if (!starts.empty())
        result.push_back({gpu::startSite, starts.front()});
    if (!goals.empty())
        result.push_back({gpu::goalSite, goals.front()});
    std::size_t site = gpu::firstCheckpointSite;
    for (const auto object : indicesOf<CheckpointAltar>(objects))
    {
        if (site >= gpu::altarSiteCount)
            break;
        result.push_back({site++, object});
    }
    return result;
}
} // namespace vt

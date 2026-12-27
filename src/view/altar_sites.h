#pragma once

#include "level/board_object.h"
#include <cstddef>
#include <vector>

namespace vt
{
// Where an altar of the board is drawn from.
struct AltarSite
{
    std::size_t site;   // Its place in SceneData::altars.
    std::size_t object; // Its place in LevelLayout::objects.
};

// The start, the goal and the checkpoints that the board has, in the order of their sites.
std::vector<AltarSite> altarSites(const BoardObjects& objects);
} // namespace vt

#include "generator/random_level.h"
#include "check/level_check.h"
#include "generator/gravel_patches.h"
#include "generator/maze_layout.h"

namespace vt
{
LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings)
{
    LevelDefinition level;
    level.physics = settings;
    level.layout.floorPatternSeed = seed;
    generateMaze(level.layout, seed);
    // The gravel comes first, so that the floors of columns cover it.
    auto& areas = level.layout.areas;
    areas.insert(areas.begin(), gravelPatches(level.layout, seed));
    checkLevel(level);
    return level;
}
} // namespace vt

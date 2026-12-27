#include "level/builtin_levels.h"
#include "level/altar.h"
#include "level/gravel_patches.h"
#include "level/maze_layout.h"

namespace vt
{
LevelDefinition makePrototypeLevel()
{
    LevelDefinition level;
    level.halfSize = {8, 10};
    level.objects = {std::make_shared<StartAltar>(glm::vec2(-2.5f, -4.5f)),
                     std::make_shared<GoalAltar>(glm::vec2(3.5f, 6.5f)),
                     std::make_shared<CheckpointAltar>(glm::vec2(-1.45f, -2.55f)),
                     std::make_shared<CheckpointAltar>(glm::vec2(.55f, 3.55f))};
    level.holes = {
        {{-.35f, -4.5f}, .96f}, {{-3.6f, -.5f}, 1.18f}, {{2.9f, 1.7f}, 1.28f}, {{-1.2f, 5.35f}, 1.06f}};
    level.materialRegions = {circleRegion({-1.4f, -1.0f}, .9f, BoardMaterial::Grip)};
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings)
{
    auto level = makePrototypeLevel();
    level.setPhysicsSettings(settings);
    level.floorPatternSeed = seed;
    generateMaze(level, seed);
    level.materialRegions = {gravelPatches(level, seed)};
    return level;
}
} // namespace vt

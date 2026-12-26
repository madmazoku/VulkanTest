#include "level/builtin_levels.h"
#include "level/maze_layout.h"

namespace vt
{
LevelDefinition makePrototypeLevel()
{
    LevelDefinition level;
    level.halfSize = {8, 10};
    level.raisedAltars = true;
    level.startHeight = .4f * standardBallRadius;
    level.goalDepth = .6f * standardBallRadius;
    level.start = {-2.5f, -4.5f};
    level.goal = {3.5f, 6.5f};
    level.holes = {
        {{-.35f, -4.5f}, .96f}, {{-3.6f, -.5f}, 1.18f}, {{2.9f, 1.7f}, 1.28f}, {{-1.2f, 5.35f}, 1.06f}};
    level.materialRegions.front() = {BoardSurface::Floor, {-1.4f, -1.0f}, .9f, BoardMaterial::Grip};
    level.checkpoints = {{{{-1.45f, -2.55f}, .77f}, {{.55f, 3.55f}, .77f}}};
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const BoardPhysicsSettings& settings)
{
    auto level = makePrototypeLevel();
    level.setPhysicsSettings(settings);
    level.materialRegions = {};
    level.floorPatternSeed = seed;
    generateMaze(level, seed);
    return level;
}
} // namespace vt

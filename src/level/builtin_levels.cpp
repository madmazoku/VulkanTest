#include "level/builtin_levels.h"
#include "level/altar.h"
#include "level/gravel_patches.h"
#include "level/maze_layout.h"
#include <cmath>
#include <glm/gtc/constants.hpp>

namespace vt
{
LevelDefinition makePrototypeLevel()
{
    LevelDefinition level;
    auto& layout = level.layout;
    layout.halfSize = {8, 10};
    layout.objects = {std::make_shared<StartAltar>(glm::vec2(-2.5f, -4.5f)),
                      std::make_shared<GoalAltar>(glm::vec2(3.5f, 6.5f)),
                      std::make_shared<CheckpointAltar>(glm::vec2(-1.45f, -2.55f)),
                      std::make_shared<CheckpointAltar>(glm::vec2(.55f, 3.55f))};
    layout.holes = {
        {{-.35f, -4.5f}, .96f}, {{-3.6f, -.5f}, 1.18f}, {{2.9f, 1.7f}, 1.28f}, {{-1.2f, 5.35f}, 1.06f}};
    layout.materialRegions = {circleRegion({-1.4f, -1.0f}, .9f, BoardMaterial::Grip)};
    return level;
}

LevelDefinition makeMaterialLevel()
{
    LevelDefinition level;
    auto& layout = level.layout;
    layout.halfSize = {8, 10};
    layout.spawn = {-5, 0};
    const auto add = [&](const SurfaceMaterial& material)
    {
        layout.materials.push_back(material);
        return static_cast<BoardMaterial>(layout.materials.size() - 1);
    };
    const auto basalt =
        add({.contact = {.55f, .40f, .012f, .45f}, .grain = .08f, .color = {.25f, .25f, .28f}});
    auto red = layout.materials[static_cast<std::size_t>(BoardMaterial::Grip)];
    red.color = {1.f, .55f, .45f};
    const auto redGravel = add(red);

    // An uneven blob with a clearing in the middle.
    std::vector<glm::vec2> blob;
    constexpr int corners = 96;
    for (int i = 0; i < corners; ++i)
    {
        const float angle = glm::two_pi<float>() * float(i) / corners;
        const float radius = 2.6f + .7f * std::sin(3 * angle) + .35f * std::cos(5 * angle);
        blob.emplace_back(radius * std::cos(angle), radius * std::sin(angle));
    }
    MaterialRegion field{basalt, {std::move(blob)}};
    field.contours.push_back(circleContour({0, 0}, .9f, circleDirections(64)));
    layout.materialRegions = {
        std::move(field),
        {BoardMaterial::Grip, {{{-4, 1.2f}, {-1.5f, 1.8f}, {0, 1.3f}, {0, 4.8f}, {-4, 4.4f}}}},
        {redGravel, {{{0, 1.3f}, {3.8f, 1.2f}, {2.6f, 2.8f}, {4, 4.6f}, {0, 4.8f}}}},
        circleRegion({-2, 3.3f}, .6f, BoardMaterial::Smooth),
    };
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings)
{
    auto level = makePrototypeLevel();
    level.physics = settings;
    level.layout.floorPatternSeed = seed;
    generateMaze(level.layout, seed);
    level.layout.materialRegions = {gravelPatches(level.layout, seed)};
    return level;
}
} // namespace vt

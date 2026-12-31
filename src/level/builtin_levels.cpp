#include "level/builtin_levels.h"
#include "level/altar.h"
#include "level/area_fill.h"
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
                      std::make_shared<CheckpointAltar>(glm::vec2(-.9f, -1.8f)),
                      std::make_shared<CheckpointAltar>(glm::vec2(.55f, 3.55f))};
    layout.areas = {circularPit({0, -4.5f}, .96f), circularPit({-3.6f, -.5f}, 1.18f),
                    circularPit({3.1f, 1.7f}, 1.28f), circularPit({-1.8f, 5.35f}, 1.06f),
                    circleArea({-1.4f, -1.0f}, .9f, BoardMaterial::Gravel)};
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
    auto red = materialIn(layout.materials, BoardMaterial::Gravel);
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
    BoardArea field{basalt, {std::move(blob)}};
    field.contours.push_back(circleContour({0, 0}, .9f, circleDirections(64)));
    layout.areas = {
        std::move(field),
        {BoardMaterial::Gravel, {{{-4, 1.2f}, {-1.5f, 1.8f}, {0, 1.3f}, {0, 4.8f}, {-4, 4.4f}}}},
        {redGravel, {{{0, 1.3f}, {3.8f, 1.2f}, {2.6f, 2.8f}, {4, 4.6f}, {0, 4.8f}}}},
        circleArea({-2, 3.3f}, .6f, BoardMaterial::Lawn),
    };
    return level;
}

LevelDefinition makeColumnLevel()
{
    LevelDefinition level;
    level.physics.terrain.relief = .4f;
    auto& layout = level.layout;
    layout.halfSize = {8, 10};
    layout.spawn = {-3, -2};
    // The same basalt on every level.
    const auto basalt = [&](SurfaceLevel surfaceLevel, const CellSpec& cells)
    {
        SurfaceMaterial material{
            .contact = {.55f, .40f, .012f, .45f}, .grain = .08f, .color = {.25f, .25f, .28f}};
        material.level = surfaceLevel;
        material.fill = cellFill(cells);
        layout.materials.push_back(material);
        return static_cast<BoardMaterial>(layout.materials.size() - 1);
    };
    const auto wall = basalt(SurfaceLevel::Wall, {.width = .7f, .unevenness = .15f});
    const auto stones = basalt(SurfaceLevel::Pit, {.width = .6f, .unevenness = .12f});
    const auto steps = basalt(SurfaceLevel::Floor, {.width = .6f, .unevenness = .12f});
    layout.areas = {
        {wall, {{{-6, 2}, {-1.5f, 2}, {-1.5f, 6.5f}, {-6, 5}}}},
        circleArea({3.4f, 4}, 2.1f, stones),
        wallArea({{-5, -6}, {-1, -6}}), // An ordinary wall to compare with.
        circleArea({3.4f, -3.2f}, 2.2f, steps),
        circularPit({-3, -7.25f}, 1.4f), // Partly under the ordinary wall.
    };
    return level;
}

LevelDefinition makeRandomLevel(std::uint32_t seed, const PhysicsSettings& settings)
{
    LevelDefinition level;
    level.physics = settings;
    level.layout.floorPatternSeed = seed;
    generateMaze(level.layout, seed);
    level.layout.areas.push_back(gravelPatches(level.layout, seed));
    return level;
}
} // namespace vt

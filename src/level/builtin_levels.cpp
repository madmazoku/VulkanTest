#include "level/builtin_levels.h"
#include "level/altar.h"
#include "level/area_fill.h"
#include "level/planter.h"
#include <cmath>
#include <glm/gtc/constants.hpp>
#include <memory>
#include <utility>
#include <vector>

namespace vt
{
LevelDefinition makePrototypeLevel()
{
    LevelDefinition level;
    auto& layout = level.layout;
    layout.halfSize = {8, 10};
    layout.objects = {startAltar(glm::vec2(-2.5f, -4.5f)), goalAltar(glm::vec2(3.5f, 6.5f)),
                      checkpointAltar(glm::vec2(-.9f, -1.8f)), checkpointAltar(glm::vec2(.55f, 3.55f))};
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
    const auto add = [&](SurfaceMaterial material)
    {
        layout.materials.push_back(std::move(material));
        return static_cast<BoardMaterial>(layout.materials.size() - 1);
    };
    // The same basalt on every level.
    const auto wall = add(columnBasalt(SurfaceLevel::Wall, {.width = .7f, .unevenness = .15f}));
    const auto stones = add(columnBasalt(SurfaceLevel::Pit, {.width = .6f, .unevenness = .12f}));
    const auto steps = add(columnBasalt(SurfaceLevel::Floor, {.width = .6f, .unevenness = .12f}));
    auto lava = columnBasalt(SurfaceLevel::Pit, {.width = .45f, .unevenness = .05f});
    lava.molten = true;
    const auto plates = add(std::move(lava));
    layout.areas = {
        {wall, {{{-6, 2}, {-1.5f, 2}, {-1.5f, 6.5f}, {-6, 5}}}},
        circleArea({3.4f, 4}, 2.1f, stones),
        wallArea({{-5, -6}, {-1, -6}}), // An ordinary wall to compare with.
        circleArea({3.4f, -3.2f}, 2.2f, steps),
        circularPit({-3, -7.25f}, 1.4f), // Partly under the ordinary wall.
        circleArea({3.6f, -7.6f}, 1.3f, plates),
    };
    return level;
}

LevelDefinition makeBodyLevel()
{
    LevelDefinition level;
    level.physics.terrain.relief = .4f;
    auto& layout = level.layout;
    layout.halfSize = {8, 8};
    layout.spawn = {-3.4f, 0};
    layout.materials.push_back({.contact = {.35f, .25f, .010f, .45f}, .color = {.52f, .22f, .12f}});
    const auto clay = static_cast<BoardMaterial>(layout.materials.size() - 1);
    // The foot goes into the slab, so no gap shows.
    constexpr float sunk = -.1f;
    const auto cylinder = [&](float radius, float height, int shownSides, int solidSides)
    {
        constexpr float bevel = .04f;
        const glm::vec2 profile[] = {{0, sunk},
                                     {radius, sunk},
                                     {radius, sunk},
                                     {radius, height - bevel},
                                     {radius - .3f * bevel, height - .3f * bevel},
                                     {radius - bevel, height},
                                     {0, height}};
        const glm::vec2 plain[] = {{0, sunk}, {radius, sunk}, {radius, height}, {0, height}};
        return std::make_shared<const BodyShape>(
            BodyShape{revolve(profile, shownSides), revolve(plain, solidSides)});
    };
    const auto low = cylinder(.3f, .2f, 48, 16), tall = cylinder(.35f, 1.2f, 48, 16);
    const auto stand = [&](glm::vec2 center, std::shared_ptr<const BodyShape> shape)
    {
        return std::make_shared<const BoardObject>(
            ObjectDesign{.seat = roundSeat(center, 1), .bodies = {{std::move(shape), {}, clay}}});
    };
    layout.objects = {stand({0, 0}, low), stand({0, 4}, tall)};
    return level;
}

LevelDefinition makePlanterLevel()
{
    LevelDefinition level;
    level.physics.terrain.relief = .4f;
    auto& layout = level.layout;
    layout.halfSize = {8, 8};
    layout.spawn = {-3.4f, 0};
    layout.objects = {leafPlanter({0, 0}, 0, addPlanterMaterials(layout.materials))};
    // Partly under the planter, which has a ground of its own.
    layout.areas = {circleArea({.3f, -1.4f}, 1.3f, BoardMaterial::Gravel)};
    return level;
}
} // namespace vt

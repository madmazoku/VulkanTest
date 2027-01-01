#include "board_checks.h"
#include "generator/random_level.h"
#include "level/altar.h"
#include "simulation_steps.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>

namespace vt::checks
{
void levelTerrainChecks()
{
    auto level = makeRandomLevel(41);
    BoardSimulation board(level);
    const auto flat = board.mesh();
    const auto& start = findAltar(level.layout.objects, AltarKind::Start)->seat();
    const auto& goal = findAltar(level.layout.objects, AltarKind::Goal)->seat();
    const float goalRadius = findAltar(level.layout.objects, AltarKind::Goal)->altar()->radius;
    const auto top = [](const FloorSeat& seat) { return seat.shapeHeight(seat.center); };
    expect(top(start) > 0 && std::abs(flat->floorHeight(start.center) - top(start)) < .001f &&
               top(goal) < 0 && std::abs(flat->floorHeight(goal.center) - top(goal)) < .001f &&
               flat->maxTerrainSlope() < .01f,
           "Zero background relief preserves the authored start hill and goal bowl");
    float highest = 0;
    for (const auto& object : level.layout.objects)
        if (const auto& shape = object->seat().shape)
            highest = std::max(highest, shape->heights().high);
    expectNear({{flat->floorRange().high, highest, .001f}, {flat->floorRange().low, top(goal), .001f}},
               "The measured floor range includes the slab and the authored shape");
    expectEqual(flat->floorMaterialAt({goal.center, 0}), BoardMaterial::Cup,
                "The goal bottom has a braking material independent of background roughness");
    const auto beside = [&](float share)
    { return glm::vec3(goal.center + glm::vec2(share * goalRadius, 0), 0); };
    expect(flat->floorMaterialAt(beside(.79f)) == BoardMaterial::Cup &&
               flat->floorMaterialAt(beside(.81f)) == BoardMaterial::Stone,
           "The braking material covers the inner eighty percent of the cup radius");
    steps(board, 120);
    expect(glm::distance(glm::vec2(board.frame().ball.position), start.center) < .001f,
           "A neutral ball stays on the small summit until input moves it");
}

void reliefChecks()
{
    // Columns have heights of their own, which do not scale with the relief.
    auto level = makeRandomLevel(41);
    std::erase_if(level.layout.areas,
                  [&](const BoardArea& area)
                  {
                      const auto& fill = materialIn(level.layout.materials, area.material).fill;
                      return fill && area.material != BoardMaterial::Hole;
                  });
    // So does the soil of the planters.
    std::erase_if(level.layout.objects, [](const auto& object) { return !object->altar(); });
    BoardSimulation board(level);
    const auto flat = board.mesh();
    const auto& start = *findAltar(level.layout.objects, AltarKind::Start);
    const auto& goal = *findAltar(level.layout.objects, AltarKind::Goal);

    auto settings = level.physics;
    settings.terrain = {.4f, 3.2f};
    board.restartWithPhysics(settings);
    const auto medium = board.mesh();
    settings.terrain.relief = .8f;
    board.restartWithPhysics(settings);
    const auto strong = board.mesh();
    expect(medium != strong && medium->vertices().size() == strong->vertices().size() &&
               std::ranges::equal(flat->materialMap().nodes(), strong->materialMap().nodes()) &&
               board.level().layout.objects == level.layout.objects,
           "Changing relief preserves layout, surface materials and sampling positions");
    float low = 0, high = 0, scalingError = 0;
    bool finiteNormals = true, uniformWalls = true;
    std::array<float, 4> tops{};
    for (const auto& triangle : strong->triangles())
    {
        finiteNormals &=
            std::isfinite(triangle.normal.z) && std::abs(glm::length(triangle.normal) - 1) < .001f;
        for (auto index : triangle.vertices)
        {
            const auto v = strong->vertices()[index];
            if (triangle.surface == BoardSurface::Floor &&
                glm::distance(glm::vec2(v), start.seat().center) > start.altar()->radius &&
                glm::distance(glm::vec2(v), goal.seat().center) > goal.altar()->radius)
            {
                // Outside the authored hill and cup, all heights scale with the terrain.
                low = std::min(low, v.z);
                high = std::max(high, v.z);
                scalingError = std::max(scalingError, std::abs(v.z - 2 * medium->vertices()[index].z));
            }
            if (triangle.surface == BoardSurface::WallTop)
                uniformWalls &= v.z == level.layout.wallHeight;
            if (triangle.surface == BoardSurface::Frame)
            {
                const auto offset = glm::abs(glm::vec2(v)) - level.layout.halfSize;
                const std::size_t side = offset.x > offset.y ? (v.x < 0 ? 0 : 1) : (v.y < 0 ? 2 : 3);
                auto& top = tops[side];
                top = std::max(top, v.z);
            }
        }
    }
    expect(finiteNormals && scalingError < .0001f && std::abs(low + .4f) < .001f &&
               std::abs(high - .4f) < .001f,
           "Doubling relief doubles the same background heights up to the specified crest and trough");
    expect(uniformWalls && std::ranges::all_of(tops, [&](float z) { return z == level.layout.wallHeight; }) &&
               level.layout.wallHeight - high >= 1.6f - .001f,
           "All four walls have one top elevation at least 1.6 m above every crest");
    expect(strong->maxTerrainSlope() > medium->maxTerrainSlope() && strong->maxTerrainSlope() < 60,
           "The applied slope readout responds to actual terrain gradients");
    bool safe = true;
    for (const auto* checkpoint : altarsOf(level.layout.objects, AltarKind::Checkpoint))
        for (float delta : {-.75f, 0.f, .75f})
        {
            const auto center = checkpoint->seat().center;
            safe &= std::abs(strong->floorHeight(center + glm::vec2(delta * checkpoint->altar()->radius, 0)) -
                             strong->floorHeight(center)) < .002f;
        }
    expect(safe, "Checkpoint respawn pads stay level at full relief");
    settings.terrain.scale = TerrainSettings::maxScale;
    board.restartWithPhysics(settings);
    float different = 0;
    for (int y = -8; y <= 8; ++y)
        for (int x = -6; x <= 6; ++x)
            different += std::abs(strong->floorHeight({x + .13f, y + .23f}) -
                                  board.mesh()->floorHeight({x + .13f, y + .23f}));
    expect(different > 1 &&
               std::ranges::equal(board.mesh()->materialMap().nodes(), strong->materialMap().nodes()),
           "Feature size changes the terrain while keeping the floor finish map");
    board.reset(level);
    settings.terrain.scale = 3.2f;
    board.restartWithPhysics(settings);
    expect(std::equal(board.mesh()->vertices().begin(), board.mesh()->vertices().end(),
                      strong->vertices().begin(), strong->vertices().end()),
           "Reapplying relief and feature size reproduces the mesh exactly");
}

void shortWaveChecks()
{
    auto shortWaves = makeRandomLevel(10);
    shortWaves.physics.terrain = {TerrainSettings::maxRelief, TerrainSettings::minScale};
    expect(BoardMesh(shortWaves).maxTerrainSlope() < 65.f,
           "A near-tangent hole at the shortest wavelength does not create an artificial 80-degree slope");
}

void reliefRouteChecks()
{
    for (const float relief : {0.f, TerrainSettings::maxRelief})
    {
        auto route = makePrototypeLevel();
        route.physics.terrain = {relief, 3.2f};
        BoardSimulation board(route);
        bool visited = true;
        const auto steer = [&](const BoardObject& altar)
        {
            const auto& ball = board.frame().ball;
            board.step({(altar.seat().center - glm::vec2(ball.position)) - glm::vec2(ball.velocity), 35});
        };
        for (const auto checkpoint : altarIndices(route.layout.objects, AltarKind::Checkpoint))
        {
            for (int tick = 0; tick < 1200 && board.frame().respawnObject != checkpoint; ++tick)
                steer(*route.layout.objects[checkpoint]);
            visited &= board.frame().respawnObject == checkpoint;
        }
        for (int tick = 0; tick < 1800 && !board.frame().finished; ++tick)
            steer(*findAltar(route.layout.objects, AltarKind::Goal));
        expect(visited && board.frame().finished && board.frame().respawns == 0,
               "Normal tilt can visit both checkpoints and settle in the authored cup on flat and maximum "
               "terrain");
    }
}

void reliefEnclosureChecks()
{
    LevelDefinition enclosure;
    enclosure.layout.halfSize = {4, 4};
    enclosure.layout.spawn = {0, 0};
    enclosure.physics.terrain = {TerrainSettings::maxRelief, 3.2f};
    BoardSimulation board(enclosure);
    for (const auto direction :
         {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1), glm::vec2(1, 1)})
    {
        board.reset(enclosure);
        bool inside = true;
        for (int i = 0; i < 300; ++i)
        {
            board.step({direction, 60});
            inside &=
                glm::all(glm::lessThanEqual(glm::abs(glm::vec2(board.frame().ball.position)) + ballRadius,
                                            enclosure.layout.halfSize + glm::vec2(.001f)));
        }
        expect(inside && glm::dot(glm::vec2(board.frame().ball.position), glm::normalize(direction)) > 3,
               "At maximum relief and tilt the ball reaches the perimeter and stays inside");
    }
}

void localReliefChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {6, 6};
    level.physics.terrain = {TerrainSettings::maxRelief, TerrainSettings::minScale};
    level.layout.floorPatternSeed = 41;
    const BoardMesh plain(level);
    auto larger = level;
    larger.layout.halfSize *= 2.f;
    const BoardMesh expanded(larger);
    float extentError = 0;
    for (int i = -4; i < 5; ++i)
        for (int j = -4; j < 5; ++j)
        {
            const glm::vec2 p{i + .11f, j + .07f};
            extentError = std::max(extentError, std::abs(plain.floorHeight(p) - expanded.floorHeight(p)));
        }
    expect(extentError < .0001f, "Expanding the arena preserves local relief at the same world coordinates");

    level.layout.areas.push_back(circularPit({0, 0}, .75f));
    const BoardMesh carved(level);

    float minRim = level.physics.terrain.amplitude(), maxRim = -minRim, rimError = 0;
    int rimPoints = 0;
    float groundError = 0;
    for (const auto& tri : carved.triangles())
    {
        if (tri.surface != BoardSurface::Floor)
            continue;
        const auto [a, b, c] = tri.vertices;
        const auto centroid = (carved.vertices()[a] + carved.vertices()[b] + carved.vertices()[c]) / 3.f;
        if (glm::length(glm::vec2(centroid)) < 1.2f)
            groundError = std::max(groundError, std::abs(centroid.z - plain.floorHeight(centroid)));
    }
    expect(groundError < .0001f, "A pit preserves the terrain planes all the way to its rim");
    bool submerged = true;
    for (const auto& tri : carved.triangles())
        for (auto index : tri.vertices)
        {
            const auto v = carved.vertices()[index];
            if (tri.surface == BoardSurface::Lava)
                submerged &= v.z == lavaHeight;
            if (tri.surface != BoardSurface::Hole || std::abs(glm::length(glm::vec2(v)) - .75f) > .001f)
                continue;
            ++rimPoints;
            minRim = std::min(minRim, v.z);
            maxRim = std::max(maxRim, v.z);
            // The lip must follow the actual triangle the ball used before the cut.
            const float expected = plain.floorHeight(glm::vec2(v));
            rimError = std::max(rimError, std::abs(v.z - expected));
        }
    expect(rimPoints > 60 && maxRim - minRim > .08f && rimError < .0001f && submerged,
           "The hole cuts the hillside at its natural elevation above a common level lava surface");
}
} // namespace vt::checks

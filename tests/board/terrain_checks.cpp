#include "board_checks.h"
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
    const auto objects = level.objects();
    expect(std::abs(flat->floorHeight(level.start) - objects[0]->seat().rise() - level.startHeight) < .001f &&
               std::abs(flat->floorHeight(level.goal) - objects[1]->seat().rise() + level.goalDepth) <
                   .001f &&
               flat->maxTerrainSlope() < .01f,
           "Zero background relief preserves the authored start hill and goal bowl");
    expect(flat->materialAt(BoardSurface::Floor, {level.goal, 0}) == BoardMaterial::Cup,
           "The goal bottom has a braking material independent of background roughness");
    expect(flat->materialAt(BoardSurface::Floor, {level.goal + glm::vec2(.79f * level.goalRadius, 0), 0}) ==
                   BoardMaterial::Cup &&
               flat->materialAt(BoardSurface::Floor, {level.goal + glm::vec2(.81f * level.goalRadius, 0),
                                                      0}) != BoardMaterial::Cup,
           "The braking material covers the inner eighty percent of the cup radius");
    steps(board, 120);
    expect(glm::distance(glm::vec2(board.frame().ball.position), level.start) < .001f,
           "A neutral ball stays on the small summit until input moves it");
}

void reliefChecks()
{
    const auto level = makeRandomLevel(41);
    BoardSimulation board(level);
    const auto flat = board.mesh();
    const auto objects = level.objects();

    auto settings = level.physicsSettings();
    settings.terrain = {1, 8};
    board.restartWithPhysics(settings);
    const auto medium = board.mesh();
    settings.terrain.relief = 2;
    board.restartWithPhysics(settings);
    const auto strong = board.mesh();
    expect(medium != strong && medium->vertices().size() == strong->vertices().size() &&
               flat->floorPattern().samples() == strong->floorPattern().samples() &&
               board.level().start == level.start && board.level().checkpoints == level.checkpoints,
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
                glm::distance(glm::vec2(v), level.start) > level.startRadius &&
                glm::distance(glm::vec2(v), level.goal) > level.goalRadius)
            {
                // Only the terrain scales. The fixed plinth and its approach keep their thickness.
                float rise = 0;
                for (const auto& object : objects)
                {
                    const auto& site = object->seat();
                    float distance = glm::distance(glm::vec2(v), site.center);
                    if (distance >= site.socketRadius())
                        continue;
                    float t =
                        glm::clamp((distance / site.radius - site.rim) / FloorSeat::apronWidth, 0.f, 1.f);
                    rise = site.rise() * (1.f - t * t * t * (10.f + t * (6.f * t - 15.f)));
                }
                low = std::min(low, v.z - rise);
                high = std::max(high, v.z - rise);
                scalingError =
                    std::max(scalingError, std::abs((v.z - rise) - 2 * (medium->vertices()[index].z - rise)));
            }
            if (triangle.surface == BoardSurface::WallTop)
                uniformWalls &= v.z == level.wallHeight;
            if (triangle.surface == BoardSurface::Frame)
            {
                const auto offset = glm::abs(glm::vec2(v)) - level.halfSize;
                const std::size_t side = offset.x > offset.y ? (v.x < 0 ? 0 : 1) : (v.y < 0 ? 2 : 3);
                auto& top = tops[side];
                top = std::max(top, v.z);
            }
        }
    }
    expect(finiteNormals && scalingError < .0001f && std::abs(low + standardBallRadius) < .001f &&
               std::abs(high - standardBallRadius) < .001f,
           "Doubling relief doubles the same background heights up to the specified crest and trough");
    expect(uniformWalls && std::ranges::all_of(tops, [&](float z) { return z == level.wallHeight; }) &&
               level.wallHeight - high >= 4 * standardBallRadius - .001f,
           "All four walls have one top elevation at least four standard radii above every crest");
    expect(strong->maxTerrainSlope() > medium->maxTerrainSlope() && strong->maxTerrainSlope() < 60,
           "The applied slope readout responds to actual terrain gradients");
    bool safe = true;
    for (const auto& pad : level.checkpoints)
        for (float delta : {-.75f, 0.f, .75f})
            safe &= std::abs(strong->floorHeight(pad.center + glm::vec2(delta * pad.radius, 0)) -
                             strong->floorHeight(pad.center)) < .002f;
    expect(safe, "Checkpoint respawn pads stay level at full relief");
    settings.terrain.scale = 32;
    board.restartWithPhysics(settings);
    float different = 0;
    for (int y = -8; y <= 8; ++y)
        for (int x = -6; x <= 6; ++x)
            different += std::abs(strong->floorHeight({x + .13f, y + .23f}) -
                                  board.mesh()->floorHeight({x + .13f, y + .23f}));
    expect(different > 1 && board.mesh()->floorPattern().samples() == strong->floorPattern().samples(),
           "Feature size changes the terrain while keeping the floor finish map");
    board.reset(level);
    settings.terrain.scale = 8;
    board.restartWithPhysics(settings);
    expect(std::equal(board.mesh()->vertices().begin(), board.mesh()->vertices().end(),
                      strong->vertices().begin(), strong->vertices().end()),
           "Reapplying relief and feature size reproduces the mesh exactly");
}

void shortWaveChecks()
{
    auto shortWaves = makeRandomLevel(10);
    shortWaves.terrain = {2, TerrainSettings::minScale};
    expect(BoardMesh(shortWaves).maxTerrainSlope() < 65.f,
           "A near-tangent hole at the shortest wavelength does not create an artificial 80-degree slope");
}

void reliefRouteChecks()
{
    for (const float relief : {0.f, 2.f})
    {
        auto route = makePrototypeLevel();
        route.terrain = {relief, 8};
        BoardSimulation board(route);
        bool visited = true;
        for (std::size_t i = 0; i < route.checkpoints.size(); ++i)
        {
            for (int tick = 0; tick < 1200 && board.frame().activeCheckpoint != i; ++tick)
            {
                const auto& ball = board.frame().ball;
                const glm::vec2 command =
                    (route.checkpoints[i].center - glm::vec2(ball.position)) - glm::vec2(ball.velocity);
                board.step({command, 35});
            }
            visited &= board.frame().activeCheckpoint == i;
        }
        for (int tick = 0; tick < 1800 && board.frame().goal != GoalState::Complete; ++tick)
        {
            const auto& ball = board.frame().ball;
            board.step({(route.goal - glm::vec2(ball.position)) - glm::vec2(ball.velocity), 35});
        }
        expect(visited && board.frame().goal == GoalState::Complete && board.frame().respawns == 0,
               "Normal tilt can visit both checkpoints and settle in the authored cup on flat and maximum "
               "terrain");
    }
}

void reliefEnclosureChecks()
{
    LevelDefinition enclosure;
    enclosure.halfSize = {4, 4};
    enclosure.start = {0, 0};
    enclosure.goal = {-2.8f, 2.8f};
    enclosure.ball.radius = .60f;
    enclosure.terrain = {2, 8};
    BoardSimulation board(enclosure);
    for (const auto direction :
         {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1), glm::vec2(1, 1)})
    {
        board.reset(enclosure);
        bool inside = true;
        for (int i = 0; i < 300; ++i)
        {
            board.step({direction, 60});
            inside &= glm::all(
                glm::lessThanEqual(glm::abs(glm::vec2(board.frame().ball.position)) + enclosure.ball.radius,
                                   enclosure.halfSize + glm::vec2(.001f)));
        }
        expect(inside && glm::dot(glm::vec2(board.frame().ball.position), glm::normalize(direction)) > 3,
               "At maximum relief and tilt the large ball reaches the perimeter and stays inside");
    }
}

void localReliefChecks()
{
    LevelDefinition level;
    level.halfSize = {6, 6};
    level.terrain = {2, TerrainSettings::minScale};
    level.floorPatternSeed = 41;
    const BoardMesh plain(level);
    auto larger = level;
    larger.halfSize *= 2.f;
    const BoardMesh expanded(larger);
    float extentError = 0;
    for (int i = -4; i < 5; ++i)
        for (int j = -4; j < 5; ++j)
        {
            const glm::vec2 p{i + .11f, j + .07f};
            extentError = std::max(extentError, std::abs(plain.floorHeight(p) - expanded.floorHeight(p)));
        }
    expect(extentError < .0001f, "Expanding the arena preserves local relief at the same world coordinates");

    level.start = {-2, 1};
    level.startHeight = .16f;
    level.goal = {2, 1};
    level.goalDepth = .24f;
    level.checkpoints[0] = {{0, -2}, .65f};
    const BoardMesh uncut(level);
    level.holes.push_back({{0, 0}, .75f});
    const BoardMesh carved(level);
    const glm::vec2 pad = level.checkpoints[0].center;
    expect(std::abs(carved.floorHeight(level.start) - plain.floorHeight(level.start) - level.startHeight) <
                   .001f &&
               std::abs(carved.floorHeight(level.goal) - plain.floorHeight(level.goal) + level.goalDepth) <
                   .001f &&
               std::abs(carved.floorHeight(pad + glm::vec2(.30f, 0)) - plain.floorHeight(pad)) < .001f &&
               std::abs(plain.floorHeight(pad)) > .01f,
           "The summit, cup and level checkpoint are built on their local terrain elevation");

    float minRim = standardBallRadius, maxRim = -standardBallRadius, rimError = 0;
    int rimPoints = 0;
    float groundError = 0;
    for (const auto& tri : carved.triangles())
    {
        if (tri.surface != BoardSurface::Floor)
            continue;
        const auto [a, b, c] = tri.vertices;
        const auto centroid = (carved.vertices()[a] + carved.vertices()[b] + carved.vertices()[c]) / 3.f;
        if (glm::length(glm::vec2(centroid)) < 1.2f)
            groundError = std::max(groundError, std::abs(centroid.z - uncut.floorHeight(centroid)));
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
            const float expected = uncut.floorHeight(glm::vec2(v));
            rimError = std::max(rimError, std::abs(v.z - expected));
        }
    expect(rimPoints > 60 && maxRim - minRim > .08f && rimError < .0001f && submerged,
           "The hole cuts the hillside at its natural elevation above a common level lava surface");
}
} // namespace vt::checks

#include "level/altar.h"
#include "level/area_fill.h"
#include "level/board_error.h"
#include "level/builtin_levels.h"
#include "play/simulation.h"
#include "view/board_drawing.h"
#include "view_checks.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <glm/geometric.hpp>
#include <memory>
#include <vector>

namespace vt::checks
{
namespace
{
void bodyDrawingChecks()
{
    const BoardDrawing drawing(std::make_shared<BoardMesh>(makeBodyLevel()));
    const auto bodies = drawing.mesh->bodies();
    std::size_t corners = 0, batches = 0;
    for (const auto& placed : bodies)
        corners += 3 * placed.body.shape->shown.triangles.size();
    bool outward = true;
    for (const auto& batch : drawing.batches)
    {
        if (batch.surface != BoardSurface::Body)
            continue;
        const auto& placed = bodies[batches++];
        for (std::uint32_t i = 0; i < batch.range.count; ++i)
        {
            const auto& vertex = drawing.vertices[batch.range.first + i];
            const auto middle = placed.foot + glm::vec3(0, 0, .1f);
            outward &= std::abs(glm::length(vertex.normal) - 1) < .0001f &&
                       glm::dot(vertex.normal, vertex.position - middle) > 0;
        }
    }
    const auto range = drawing.ranges[static_cast<std::size_t>(BoardSurface::Body)];
    expect(batches == bodies.size() && range.count == corners,
           "A body is drawn with its detailed mesh, not with the one for the ball");
    expect(outward, "The normals of a body face outwards");
}
} // namespace

void boardVisualChecks()
{
    bodyDrawingChecks();
    constexpr float shortGap = .158f;
    const float idle = beaconHeight(shortGap, 0.f);
    const float active = beaconHeight(shortGap, 1.f);
    expect(0.f < idle && idle < active && active < shortGap, "Beacons fit below low glass at any progress");
    expect(beaconHeight(0.f, 0.f) == 0.f && beaconHeight(-.1f, 1.f) == 0.f,
           "No inverted beacon when the base reaches the glass");
    expectNear({{beaconHeight(2.f, 0.f), 1.70f, .0001}, {beaconHeight(2.f, 1.f), 1.90f, .0001}},
               "Standard beacons retain their idle and active clearances");

    auto level = makePrototypeLevel();
    BoardMesh mesh(level);
    const auto normals = floorShadingNormals(mesh);
    bool smooth = false, unit = true;
    for (const auto& tri : mesh.triangles())
        if (tri.surface == BoardSurface::Floor)
            for (auto index : tri.vertices)
            {
                unit &= std::abs(glm::length(normals[index]) - 1.f) < .0001f && normals[index].z > 0;
                smooth |= glm::distance(normals[index], tri.normal) > .05f;
            }
    expect(unit && smooth, "Curved floor lighting uses shared unit normals independent of collision faces");
    // Two walls and the frame, each of its own material.
    std::vector<BoardMaterial> added;
    for (int i = 0; i < 2; ++i)
    {
        added.push_back(static_cast<BoardMaterial>(level.layout.materials.size()));
        level.layout.materials.push_back(materialIn(level.layout.materials, BoardMaterial::Border));
    }
    level.layout.frameMaterial = added[0];
    level.layout.areas.push_back(wallArea({{-6, -8}, {-6, -6}}));
    level.layout.areas.push_back(wallArea({{6, -8}, {6, -6}}, added[1]));
    const BoardDrawing painted(std::make_shared<BoardMesh>(level));
    bool ownMaterials = true;
    std::array<int, 3> topBatches{};
    for (const auto& batch : painted.batches)
    {
        if (batch.surface == BoardSurface::Frame)
            ownMaterials &= batch.material == added[0];
        if (batch.surface == BoardSurface::InnerWall || batch.surface == BoardSurface::WallTop)
            for (std::uint32_t i = 0; i < batch.range.count; ++i)
            {
                const auto p = painted.vertices[batch.range.first + i].position;
                const bool inside = std::abs(p.x) < 7 && std::abs(p.y) < 9;
                const auto expected = !inside ? added[0] : p.x < 0 ? BoardMaterial::Border : added[1];
                ownMaterials &= batch.material == expected;
                ++topBatches[!inside ? 0 : p.x < 0 ? 1 : 2];
            }
    }
    expect(ownMaterials && std::ranges::all_of(topBatches, [](int count) { return count > 0; }),
           "The frame and every wall are drawn with materials of their own");
    const auto& wallMaterials = painted.mesh->materialMap();
    expect(wallMaterials.wallMaterialAt({-6, -7}) == BoardMaterial::Border &&
               wallMaterials.wallMaterialAt({6, -7}) == added[1] &&
               wallMaterials.wallMaterialAt({-level.layout.halfSize.x, 0}) == added[0],
           "Reflected light samples the actual wall material");
    bool apart = true, split[2]{};
    for (const auto& batch : painted.batches)
    {
        split[batch.nearAltar] |= batch.surface == BoardSurface::Floor;
        if (batch.nearAltar)
            continue;
        for (std::uint32_t i = 0; i < batch.range.count; ++i)
            for (const auto* altar : altarsOf(level.layout.objects))
            {
                const glm::vec2 point(painted.vertices[batch.range.first + i].position);
                apart &= glm::distance(point, altar->seat().center) >
                         .5f * gpu::altarSpan * altar->altar()->radius;
            }
    }
    expect(apart && split[0] && split[1], "Triangles drawn without the altars stay outside their pictures");
    for (const auto& triangle : painted.mesh->triangles())
        if (triangle.surface == BoardSurface::Frame)
            expectEqual(painted.mesh->materialAt(triangle, {}), added[0],
                        "The physical face and its draw batch share the material");
    std::vector<BoardVertex> glow;
    appendLavaGlow(glow, {});
    expect(glow.empty(), "A board without pits emits no geometry");
    LevelDefinition onePit;
    onePit.layout.areas = {circularPit({.3f, -.2f}, .8f)};
    appendLavaGlow(glow, BoardMesh(onePit).pits());
    bool inside = true, upright = false;
    for (const auto& vertex : glow)
        if (vertex.materialPoint.y >= 0)
        {
            inside &= glm::distance(glm::vec2(vertex.position), glm::vec2(.3f, -.2f)) <=
                          .8f - throatInset + .0001f &&
                      vertex.position.z >= lavaHeight && vertex.position.z < 0;
            upright |= vertex.materialPoint.y == 1 && vertex.position.z > lavaHeight + .25f;
        }
    expect(inside && upright, "The crack curtains have height and stay inside the shaft below its rim");

    LevelDefinition crowded;
    for (float x : {-2.5f, 0.f, 2.5f})
        crowded.layout.objects.push_back(checkpointAltar(glm::vec2(x, 0)));
    bool refused = false;
    try
    {
        const BoardDrawing drawing(std::make_shared<BoardMesh>(crowded));
    }
    catch (const BoardError&)
    {
        refused = true;
    }
    expect(refused, "A board with more checkpoints than the shaders can draw is refused, not drawn in part");

    LevelDefinition uneven;
    uneven.physics.terrain = {TerrainSettings::maxRelief, 3.2f};
    uneven.layout.areas = {circularPit({1.f, .5f}, .9f)};
    const BoardDrawing drawing(std::make_shared<BoardMesh>(uneven));
    const auto pit = pitsOf(uneven.layout).front();
    expectEqual(drawing.heatSources.size(), 1, "Every pit produces hot air");
    if (!drawing.heatSources.empty())
    {
        const auto& source = drawing.heatSources.front();
        expect(source.radius == pit.radius && glm::vec2(source.mouth) == pit.center &&
                   std::abs(source.mouth.z) > .001f &&
                   std::abs(source.mouth.z) <= uneven.physics.terrain.amplitude(),
               "The heat source follows the elevated rim on rough terrain");
        const LavaLightGrid grid(uneven.layout.halfSize, drawing.heatSources);
        const gpu::LavaLightDisk disk{pit.center,
                                      source.mouth.z - holeBevelDepth,
                                      pit.radius,
                                      pit.radius - throatInset,
                                      pit.reachRadius,
                                      lavaHeight,
                                      0};
        expect(!grid.disks.empty() && std::all_of(grid.disks.begin(), grid.disks.end(),
                                                  [disk](const gpu::LavaLightDisk& d) { return d == disk; }),
               "Light and hot air share the same pit and terrain elevation");
    }

    LevelDefinition elongated;
    elongated.layout.areas = {{BoardMaterial::Hole, {{{-2, -1}, {2, -1}, {2, 1}, {-2, 1}}}}};
    const BoardDrawing longPit(std::make_shared<BoardMesh>(elongated));
    const auto& longSource = longPit.heatSources.front();
    expect(longSource.reachRadius > longSource.radius && longSource.low == glm::vec2(-2, -1) &&
               longSource.high == glm::vec2(2, 1) && longPit.mesh->pitAt({1.9f, 0}) == 0,
           "The extent and impact of an elongated pit follow the contour outside its equivalent disk");
    const BoardDrawing columns(std::make_shared<BoardMesh>(makeColumnLevel()));
    bool unrounded = true;
    for (const auto& source : columns.heatSources)
        if (!columns.mesh->pits()[source.pitIndex].fill->roundsEdge())
            unrounded &= source.innerRadius == source.radius && source.throatZ == source.mouth.z;
    expect(unrounded, "Pits with plates or stones have no artificial bevel in the light source");

    const HeatSource lights[] = {
        {{-1, 0, 0}, .8f, .8f, .65f, -holeBevelDepth, lavaHeight, {-1.8f, -.8f}, {-.2f, .8f}, lavaHeight, 0},
        {{1, 0, .4f},
         .8f,
         .8f,
         .65f,
         .4f - holeBevelDepth,
         lavaHeight,
         {.2f, -.8f},
         {1.8f, .8f},
         lavaHeight,
         1}};
    const LavaLightGrid bins({16, 8}, lights);
    constexpr int side = LavaLightGrid::side;
    const auto center = bins.ranges[(side / 2) * side + side / 2];
    expect(center.y == 2 && center.x + center.y <= bins.disks.size() && bins.disks[center.x].center.x == -1 &&
               bins.disks[center.x + 1].center.x == 1,
           "Overlapping light ranges keep both disks in the same bin");
    expect(bins.ranges.front().y == 0 && bins.ranges.back().y == 0, "Distant tiles skip all lava lighting");
    const LavaLightGrid empty({4, 5}, {});
    expect(empty.disks.empty() && std::all_of(empty.ranges.begin(), empty.ranges.end(),
                                              [](glm::uvec2 range) { return range == glm::uvec2(0); }),
           "A board without pits has a valid empty light grid");
}
} // namespace vt::checks

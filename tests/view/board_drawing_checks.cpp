#include "level/altar.h"
#include "level/board_error.h"
#include "play/simulation.h"
#include "view/board_drawing.h"
#include "view_checks.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>
#include <memory>
#include <vector>

namespace vt::checks
{
void boardVisualChecks()
{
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
    level.layout.solidMaterials.frame = BoardMaterial::Stone;
    level.layout.solidMaterials.crown = BoardMaterial::Gravel;
    const BoardDrawing painted(std::make_shared<BoardMesh>(level));
    for (const auto& batch : painted.batches)
    {
        if (batch.surface == BoardSurface::Frame)
            expectEqual(batch.material, BoardMaterial::Stone,
                        "The frame keeps its chosen material in the draw batch");
        if (batch.surface == BoardSurface::WallTop)
            expectEqual(batch.material, BoardMaterial::Gravel, "The crown has an independent draw material");
    }
    bool apart = true, split[2]{};
    for (const auto& batch : painted.batches)
    {
        split[batch.nearAltar] |= batch.surface == BoardSurface::Floor;
        if (batch.nearAltar)
            continue;
        for (std::uint32_t i = 0; i < batch.range.count; ++i)
            for (const auto index : indicesOf<Altar>(level.layout.objects))
            {
                const auto& seat = level.layout.objects[index]->seat();
                const glm::vec2 point(painted.vertices[batch.range.first + i].position);
                apart &= glm::distance(point, seat.center) > .5f * gpu::altarSpan * seat.radius;
            }
    }
    expect(apart && split[0] && split[1], "Triangles drawn without the altars stay outside their pictures");
    for (const auto& triangle : painted.mesh->triangles())
        if (triangle.surface == BoardSurface::Frame)
            expectEqual(painted.mesh->materialAt(triangle, {}), BoardMaterial::Stone,
                        "The physical face and its draw batch share the material");
    level.layout.holes = {};
    std::vector<BoardVertex> glow;
    appendLavaGlow(glow, level.layout.holes);
    expect(glow.empty(), "Disabled holes emit no geometry");
    level.layout.holes.push_back({{.3f, -.2f}, .8f});
    appendLavaGlow(glow, level.layout.holes);
    bool inside = true, upright = false;
    for (const auto& vertex : glow)
        if (vertex.materialPoint.y >= 0)
        {
            inside &= glm::distance(glm::vec2(vertex.position), level.layout.holes[0].center) <=
                          level.layout.holes[0].radius * throatScale + .0001f &&
                      vertex.position.z >= lavaHeight && vertex.position.z < 0;
            upright |= vertex.materialPoint.y == 1 && vertex.position.z > lavaHeight + .25f;
        }
    expect(inside && upright, "The crack curtains have height and stay inside the shaft below its rim");

    LevelDefinition crowded;
    for (float x : {-2.5f, 0.f, 2.5f})
        crowded.layout.objects.push_back(std::make_shared<CheckpointAltar>(glm::vec2(x, 0)));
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
    uneven.layout.holes = {{{1.f, .5f}, .9f}};
    const BoardDrawing drawing(std::make_shared<BoardMesh>(uneven));
    const auto& hole = uneven.layout.holes.front();
    expectEqual(drawing.heatSources.size(), 1, "Every pit produces hot air");
    if (!drawing.heatSources.empty())
    {
        const auto& source = drawing.heatSources.front();
        expect(source.radius == hole.radius && glm::vec2(source.mouth) == hole.center &&
                   std::abs(source.mouth.z) > .001f &&
                   std::abs(source.mouth.z) <= uneven.physics.terrain.amplitude(),
               "The heat source follows the elevated rim on rough terrain");
        const LavaLightGrid grid(uneven.layout.halfSize, drawing.heatSources);
        const gpu::LavaLightDisk disk{hole.center, source.mouth.z - holeBevelDepth, hole.radius};
        expect(!grid.disks.empty() && std::all_of(grid.disks.begin(), grid.disks.end(),
                                                  [disk](const gpu::LavaLightDisk& d) { return d == disk; }),
               "Light and hot air share the same pit and terrain elevation");
    }

    const HeatSource lights[] = {{{-1, 0, 0}, .8f}, {{1, 0, .4f}, .8f}};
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
           "A board without holes has a valid empty light grid");
}
} // namespace vt::checks

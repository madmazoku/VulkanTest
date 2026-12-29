#include "board/terrain_relief.h"
#include "board_checks.h"
#include "level/altar.h"
#include "level/altar_runes.h"
#include "play/simulation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>
#include <glm/trigonometric.hpp>
#include <map>
#include <optional>
#include <utility>
#include <vector>

namespace vt::checks
{
namespace
{
void checkLocalSeatMesh(const BoardMesh& mesh, const BoardObjects& objects, float relief)
{
    const auto& pad = objects[2]->seat();
    int padFaces = 0;
    bool local = true;
    for (const auto& t : mesh.triangles())
    {
        if (t.surface != BoardSurface::Floor)
            continue;
        bool onPad = true;
        for (const auto index : t.vertices)
        {
            const glm::vec2 p = mesh.vertices()[index];
            onPad &= glm::distance(p, pad.center) <= pad.socketRadius() + .0001f;
            if (relief > 0 && std::ranges::none_of(objects,
                                                   [&](const auto& object)
                                                   {
                                                       const auto& site = object->seat();
                                                       return glm::distance(p, site.center) <=
                                                              site.socketRadius() + .0001f;
                                                   }))
            {
                local &= glm::distance(p, glm::round(p / terrainSpacing) * terrainSpacing) < .0001f;
            }
        }
        padFaces += onPad;
    }
    expect(local, "The socket does not extend rows across the surrounding terrain");
    expect(padFaces > 0 && padFaces < 600,
           "The level checkpoint and apron need only a few terrain-sized courses");
}

void checkAltarMaterials(const BoardMesh& mesh, const BoardObjects& objects)
{
    for (const auto& object : objects)
    {
        const auto& seat = object->seat();
        const float platformHeight = mesh.floorHeight(seat.center + glm::vec2(1.05f * seat.radius, 0));
        const auto pointAt = [&](glm::vec2 direction, float distance)
        { return seat.center + direction * (distance * seat.radius); };

        // Sample both sides of every arrow, including the tips, without depending on
        // the direction of the terrain slope or on the shape of the central stonework.
        for (const auto direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
        {
            bool foundArrow = false;
            for (float r = 1.25f; r < seat.rim; r += .01f)
            {
                const auto point = pointAt(direction, r);
                if (object->materialAt(point) != BoardMaterial::Stone)
                    continue;
                foundArrow = true;
                expectNear({{mesh.floorHeight(point), platformHeight, .0001}},
                           "All arrow stones lie on the level inner mesh");
                expectEqual(mesh.materialAt(BoardSurface::Floor, {point, 0}), BoardMaterial::Stone,
                            "Arrow stones override the terrain material");
            }
            expect(foundArrow, "Each of the four directions has its own arrow");
        }

        for (const float x : {-1.f, 1.f})
        {
            const glm::vec2 direction = glm::normalize(glm::vec2(x, 1));
            const auto gap = pointAt(direction, 1.5f);
            const auto apron = pointAt(direction, seat.rim + .5f * FloorSeat::apronWidth);
            const auto ground = x < 0 ? BoardMaterial::Gravel : BoardMaterial::Lawn;
            expectNear({{mesh.floorHeight(gap), platformHeight, .0001}},
                       "The ground between arrows belongs to the inner mesh");
            expect(!object->materialAt(gap) && !object->materialAt(apron) &&
                       mesh.materialAt(BoardSurface::Floor, {gap, 0}) == ground &&
                       mesh.materialAt(BoardSurface::Floor, {apron, 0}) == ground,
                   "The platform gaps and apron preserve the original lawn or gravel");
        }
    }
}

void checkSeatJoins(const BoardMesh& mesh, const BoardMesh& uncut, const BoardObjects& objects, float relief)
{
    using Edge = std::pair<std::uint32_t, std::uint32_t>;
    std::map<Edge, std::vector<glm::vec3>> edges;
    for (const auto& tri : mesh.triangles())
        if (tri.surface == BoardSurface::Floor)
            for (int j = 0; j < 3; ++j)
                edges[std::minmax(tri.vertices[j], tri.vertices[(j + 1) % 3])].push_back(tri.normal);

    for (const auto& object : objects)
    {
        const auto& site = object->seat();
        const float rim = site.radius * site.rim, cut = site.socketRadius();
        float low = 1e3f, high = -1e3f, cutLow = 1e3f, cutHigh = -1e3f;
        float rimDot = 1.f, cutDot = 1.f, minUp = 1.f;
        int rimEdges = 0, cutEdges = 0;
        for (const auto& [edge, normals] : edges)
        {
            const auto a = mesh.vertices()[edge.first], b = mesh.vertices()[edge.second];
            const float r = glm::distance(site.center, glm::vec2(a)),
                        s = glm::distance(site.center, glm::vec2(b));
            if (std::min(r, s) > cut + .01f)
                continue;
            expectEqual(normals.size(), 2, "Every altar and apron edge is shared by two floor faces");
            if (normals.size() != 2)
                continue;
            const float cosine = glm::dot(normals[0], normals[1]);
            if (std::min(r, s) >= rim - .00001f && std::max(r, s) <= cut + .002f)
                minUp = std::min({minUp, normals[0].z, normals[1].z});
            if (std::abs(r - rim) < 1e-5f && std::abs(s - rim) < 1e-5f)
            {
                ++rimEdges;
                low = std::min(low, a.z);
                high = std::max(high, a.z);
                rimDot = std::min(rimDot, cosine);
            }
            // A cut chord stays within its sagitta of the circle.
            if (std::abs(r - cut) < .005f && std::abs(s - cut) < .005f)
            {
                ++cutEdges;
                cutLow = std::min(cutLow, a.z);
                cutHigh = std::max(cutHigh, a.z);
                cutDot = std::min(cutDot, cosine);
            }
        }
        expect(rimEdges >= 24 && cutEdges >= rimEdges && high - low < .0001f,
               "The edge of the circular inner mesh stays level along the entire cut");
        constexpr int samples = 512;
        float mean = 0;
        glm::vec2 moment(0);
        for (int i = 0; i < samples; ++i)
        {
            const float angle = glm::two_pi<float>() * (i + .5f) / samples;
            const glm::vec2 direction(std::cos(angle), std::sin(angle));
            const float h = uncut.floorHeight(site.center + cut * direction);
            mean += h / samples;
            moment += direction * h / float(samples);
        }
        expectNear({{low, mean, .0001}},
                   "The platform sits at the mean height of the original cut circumference");
        if (glm::length(moment) > .02f)
            expect(cutHigh - cutLow > .05f * site.radius,
                   "The outer edge retains a measurable tilt on a hillside");
        expect(std::min(rimDot, cutDot) > std::cos(glm::radians(1.f)),
               "The stone and terrain joins stay within one degree");
        expect(minUp > std::cos(glm::radians(20.f)),
               "The approach leaves room for rolling resistance under a 25 degree tilt");
        if (relief == 0)
        {
            bool flat = std::abs(low) < .0001f && std::max(std::abs(cutLow), std::abs(cutHigh)) < .0001f;
            for (const auto& v : mesh.vertices())
            {
                const float distance = glm::distance(site.center, glm::vec2(v));
                // Outside the authored hill or cup, every vertex of the platform and apron
                // lies on the ground plane, including vertices inserted by the terrain cut.
                if (distance >= site.radius && distance <= cut + .0001f)
                    flat &= std::abs(v.z) < .0001f;
            }
            expect(flat, "Flat ground and the whole altar approach share the same plane");
        }
        else
            expect(cutHigh - cutLow > .001f, "A cut in rough ground retains a varying edge height");
    }
}
} // namespace

void altarChecks()
{
    auto level = makePrototypeLevel();
    level.layout.holes.clear();
    level.layout.floorPatternSeed = 412;
    level.layout.halfSize = {8, 8};
    level.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-4, -4)),
                            std::make_shared<GoalAltar>(glm::vec2(4, -4)),
                            std::make_shared<CheckpointAltar>(glm::vec2(-4, 4)),
                            std::make_shared<CheckpointAltar>(glm::vec2(4, 4))};
    level.layout.materialRegions.clear();
    for (const auto& object : level.layout.objects)
    {
        const auto p = object->seat().center;
        level.layout.materialRegions.push_back(
            {BoardMaterial::Gravel,
             {{p + glm::vec2(-3, -3), p + glm::vec2(0, -3), p + glm::vec2(0, 3), p + glm::vec2(-3, 3)}}});
    }
    for (const float relief : {0.f, TerrainSettings::maxRelief})
    {
        level.physics.terrain = {relief, TerrainSettings::minScale};
        const BoardMesh mesh(level);
        LevelDefinition original;
        original.layout.halfSize = level.layout.halfSize;
        original.layout.floorPatternSeed = level.layout.floorPatternSeed;
        original.physics.terrain = level.physics.terrain;
        const BoardMesh uncut(original);
        checkLocalSeatMesh(mesh, level.layout.objects, relief);
        checkAltarMaterials(mesh, level.layout.objects);
        checkSeatJoins(mesh, uncut, level.layout.objects, relief);
    }
}

void altarRuneChecks()
{
    // Each altar site gets a distinct, repeatable phrase of 12 Elder Futhark runes.
    // Phrases use all 24 glyphs across layouts and survive restarts and physics edits.
    std::array<bool, elderFutharkCount> seenGlyphs{};
    for (std::uint32_t seed : {0u, 1u, 42u, 913u, 2026u, 0xDEADBEEFu})
    {
        const auto first = altarRunePhrases(seed);
        const auto repeat = altarRunePhrases(seed);
        expect(first == repeat, "Altar rune phrases must be deterministic for a layout seed");
        for (std::size_t site = 0; site < first.size(); ++site)
        {
            std::array<bool, elderFutharkCount> used{};
            for (std::uint8_t glyph : first[site])
            {
                expect(glyph < elderFutharkCount && !used[glyph],
                       "Each altar phrase must choose 12 distinct glyphs from the 24-glyph set");
                used[glyph] = true;
                seenGlyphs[glyph] = true;
            }
            for (std::size_t other = site + 1; other < first.size(); ++other)
                expect(first[site] != first[other],
                       "Each altar site on a board must have a distinct rune phrase");
        }
    }
    expect(std::all_of(seenGlyphs.begin(), seenGlyphs.end(), [](bool v) { return v; }),
           "Phrase selection must draw from the full 24-glyph Elder Futhark set");
    const auto proto = altarRunePhrases(std::nullopt);
    expect(proto[2] != proto[3], "Both checkpoints on a prototype level must carry different phrases");
    BoardSimulation runeSim(makeRandomLevel(913));
    const auto initialPhrases = altarRunePhrases(runeSim.level().layout.floorPatternSeed);
    auto modified = runeSim.level().physics;
    modified.terrain.relief = .48f;
    runeSim.restartWithPhysics(modified);
    expect(altarRunePhrases(runeSim.level().layout.floorPatternSeed) == initialPhrases,
           "Altar rune phrases must survive restarts and physics changes");
}
} // namespace vt::checks

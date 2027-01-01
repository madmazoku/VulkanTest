#include "board/terrain_relief.h"
#include "board_checks.h"
#include "generator/random_level.h"
#include "level/altar.h"
#include "level/altar_runes.h"
#include "play/simulation.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <optional>
#include <vector>

namespace vt::checks
{
namespace
{
void checkLocalSeatMesh(const BoardMesh& mesh, const BoardObjects& objects, float relief)
{
    constexpr float rounding = .001f; // A cut may move that far to clear the grid lines.
    std::vector<int> faces(objects.size());
    bool local = true;
    for (const auto& t : mesh.triangles())
    {
        if (t.surface != BoardSurface::Floor)
            continue;
        if (t.owner.part == BoardPart::Object)
            ++faces[t.owner.index];
        for (const auto index : t.vertices)
        {
            const glm::vec2 p = mesh.vertices()[index];
            if (relief > 0 && std::ranges::none_of(objects, [&](const auto& object)
                                                   { return object->seat().rim.closerThan(rounding, p); }))
                local &= glm::distance(p, glm::round(p / terrainSpacing) * terrainSpacing) < rounding;
        }
    }
    expect(local, "A cut does not extend rows across the surrounding terrain");
    expect(faces[2] > 0 && faces[2] < 300, "A level checkpoint needs only a fan of triangles");
}

void checkAltarMaterials(const BoardMesh& mesh, const BoardObjects& objects)
{
    for (const auto* object : objectsOf<Altar>(objects))
    {
        const auto& seat = object->seat();
        const float radius = object->radius(), rim = (seat.rim.high.x - seat.center.x) / radius;
        const float platformHeight = mesh.floorHeight(seat.center + glm::vec2(1.05f * radius, 0));
        const auto pointAt = [&](glm::vec2 direction, float distance)
        { return seat.center + direction * (distance * radius); };

        // Sample both sides of every arrow, including the tips, without depending on
        // the direction of the terrain slope or on the shape of the central stonework.
        for (const auto direction : {glm::vec2(1, 0), glm::vec2(-1, 0), glm::vec2(0, 1), glm::vec2(0, -1)})
        {
            bool foundArrow = false;
            for (float r = 1.25f; r < rim; r += .01f)
            {
                const auto point = pointAt(direction, r);
                if (object->materialAt(point) != BoardMaterial::Stone)
                    continue;
                foundArrow = true;
                expectNear({{mesh.floorHeight(point), platformHeight, .0001}},
                           "All arrow stones lie on the level slab");
                expectEqual(mesh.floorMaterialAt({point, 0}), BoardMaterial::Stone,
                            "Arrow stones override the terrain material");
            }
            expect(foundArrow, "Each of the four directions has its own arrow");
        }

        for (const float x : {-1.f, 1.f})
        {
            const glm::vec2 direction = glm::normalize(glm::vec2(x, 1));
            const auto gap = pointAt(direction, 1.5f);
            const auto beside = pointAt(direction, rim + .2f);
            const auto ground = x < 0 ? BoardMaterial::Gravel : BoardMaterial::Lawn;
            expectNear({{mesh.floorHeight(gap), platformHeight, .0001}},
                       "The ground between arrows belongs to the slab");
            expect(!object->materialAt(gap) && !object->materialAt(beside) &&
                       mesh.floorMaterialAt({gap, 0}) == ground &&
                       mesh.floorMaterialAt({beside, 0}) == ground,
                   "The gaps between the arrows and the ground beside them preserve the original lawn or "
                   "gravel");
        }
    }
}

void checkSeatJoins(const BoardMesh& mesh, const BoardMesh& uncut, const BoardObjects& objects)
{
    // The ground stays level at least this far from the rim.
    constexpr float collar = terrainSpacing;
    for (const auto* altar : objectsOf<Altar>(objects))
    {
        const auto& rim = altar->seat().rim;
        float low = 1e3f, high = -1e3f;
        for (const auto& v : mesh.vertices())
            if (rim.closerThan(collar, glm::vec2(v)) &&
                glm::distance(glm::vec2(v), altar->seat().center) >= altar->radius())
            {
                low = std::min(low, v.z);
                high = std::max(high, v.z);
            }
        expect(high - low < .0001f, "The arrows and the ground beside them share one plane");
        constexpr int samples = 32; // On each side of the rim.
        float sum = 0, length = 0;
        for (std::size_t i = 0; i < rim.outline.size(); ++i)
        {
            const auto a = rim.outline[i], b = rim.outline[(i + 1) % rim.outline.size()];
            for (int k = 0; k < samples; ++k)
                sum += glm::distance(a, b) / samples *
                       uncut.floorHeight(glm::mix(a, b, (float(k) + .5f) / samples));
            length += glm::distance(a, b);
        }
        expectNear({{low, sum / length, .0002}}, "A slab sits at the mean height of the original ground");
    }
}
} // namespace

void altarChecks()
{
    auto level = makePrototypeLevel();
    level.layout.floorPatternSeed = 412;
    level.layout.halfSize = {8, 8};
    level.layout.objects = {std::make_shared<StartAltar>(glm::vec2(-4, -4)),
                            std::make_shared<GoalAltar>(glm::vec2(4, -4)),
                            std::make_shared<CheckpointAltar>(glm::vec2(-4, 4)),
                            std::make_shared<CheckpointAltar>(glm::vec2(4, 4))};
    level.layout.areas.clear();
    for (const auto& object : level.layout.objects)
    {
        const auto p = object->seat().center;
        level.layout.areas.push_back(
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
        checkSeatJoins(mesh, uncut, level.layout.objects);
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

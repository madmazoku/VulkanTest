#include "level/builtin_levels.h"
#include "render/scene_data.h"
#include "render_checks.h"
#include "view/board_drawing.h"
#include <cmath>
#include <cstdint>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/vector_relational.hpp>
#include <memory>

namespace vt::checks
{
namespace
{
// What the shaders get for this trail.
gpu::SceneData packedTrail(const GrassTrail& trail, std::uint64_t tick)
{
    static const auto level = makePrototypeLevel();
    static const auto mesh = std::make_shared<const BoardMesh>(level);
    static const BoardDrawing drawing(mesh);
    WorldFrame world;
    world.ball.position = {0, 0, ballRadius};
    world.objects.resize(mesh->objects().size());
    world.tick = tick;
    world.grassTrail = trail;
    const BoardView view{};
    const auto camera = makeBoardCamera(1, *mesh, world, view);
    return makeSceneData({800, 800}, {drawing, world, view, {}, 1}, camera, {},
                         drawing.altars.visuals(mesh->objects(), world));
}

void touch(GrassTrail& trail, std::uint64_t tick, glm::vec2 point)
{
    trail.update(tick, FloorContact{BoardMaterial::Lawn, 0, point});
}

// Everything within the footprint of the segment lies inside the box of its block.
bool boxHolds(const gpu::SceneData& scene, int end, glm::vec2 begin)
{
    const auto& box = scene.trailBounds[end / gpu::trailBlock];
    const float reach = 1 / scene.trailScale - 1e-5f;
    const auto point = scene.trailPoints[end].position;
    return glm::all(glm::lessThanEqual(box.low, glm::min(begin, point) - reach)) &&
           glm::all(glm::greaterThanEqual(box.high, glm::max(begin, point) + reach));
}
} // namespace

void trailChecks()
{
    expectEqual(packedTrail({}, 0).trailCount, 0, "A new run has no trail");

    // More than two blocks of a bent path without a gap.
    constexpr int count = 2 * gpu::trailBlock + 3;
    static_assert(count < gpu::trailCapacity);
    GrassTrail trail;
    for (int i = 0; i < count; ++i)
        touch(trail, std::uint64_t(i), {.3f * i, .02f * i * i});
    constexpr std::uint64_t now = count + 40;
    const auto scene = packedTrail(trail, now);
    expectEqual(scene.trailCount, count, "Every sample of the trail is packed");
    expect(scene.trailScale > 0, "The footprint has a width");
    expectEqual(scene.trailPoints[0].inverseLength2, 0.f, "The trail begins with a new stroke");
    bool boxed = boxHolds(scene, 0, scene.trailPoints[0].position), measured = true, aged = true;
    for (int i = 1; i < count; ++i)
    {
        const auto begin = scene.trailPoints[i - 1].position, step = scene.trailPoints[i].position - begin;
        boxed &= boxHolds(scene, i, begin);
        measured &= std::abs(scene.trailPoints[i].inverseLength2 * glm::dot(step, step) - 1) < 1e-4f;
        aged &= std::abs(scene.trailPoints[i].age * GrassTrail::lifetimeTicks - float(now - i)) < 1e-2f;
    }
    expect(boxed, "A box holds its segments, including the one that comes from the previous block");
    expect(measured, "Every joined segment carries its inverse squared length");
    expect(aged, "The age runs from the touch to the end of the recovery");

    // The ball leaves the grass at the end of a block and comes back far away.
    GrassTrail broken;
    for (int i = 0; i < gpu::trailBlock; ++i)
        touch(broken, std::uint64_t(i), {.3f * i, .02f * i * i});
    broken.update(gpu::trailBlock, {});
    const glm::vec2 landing{-4, 5};
    touch(broken, gpu::trailBlock + 1, landing);
    const auto gap = packedTrail(broken, gpu::trailBlock + 1);
    expectEqual(gap.trailCount, gpu::trailBlock + 1, "The landing adds one sample");
    expectEqual(gap.trailPoints[gpu::trailBlock].inverseLength2, 0.f, "The landing starts a new stroke");
    const auto& box = gap.trailBounds[1];
    expectNear({{box.low.x + box.high.x, 2 * landing.x, 1e-4},
                {box.low.y + box.high.y, 2 * landing.y, 1e-4},
                {box.high.x - box.low.x, 2 / gap.trailScale, 1e-4}},
               "The box of the landing does not reach back over the gap");
}
} // namespace vt::checks

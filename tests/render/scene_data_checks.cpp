#include "level/altar.h"
#include "level/builtin_levels.h"
#include "render/scene_data.h"
#include "render_checks.h"
#include "view/board_drawing.h"
#include <memory>

namespace vt::checks
{
void sceneDataChecks()
{
    const auto level = makePrototypeLevel();
    auto mesh = std::make_shared<BoardMesh>(level);
    const BoardDrawing drawing(mesh);
    WorldFrame world;
    world.ball.position = {0, 0, ballRadius};
    world.objects.resize(mesh->objects().size());
    const BoardView view{CameraMode::TiltBoard, 1.f, {}};
    const auto camera = makeBoardCamera(16.f / 9.f, *mesh, world, view);
    const FrameScene frame{drawing, world, view, {}, 1};
    const ScenePassInputs passes{{glm::vec2(.05f), .2f, 1.f}, 1.f, true, {}};

    const auto scene =
        makeSceneData({1280, 720}, frame, camera, passes, drawing.altars.visuals(mesh->objects(), world));
    expectNear({{scene.boardSize.x, 2.f * mesh->halfSize().x, 1e-5},
                {scene.boardSize.y, 2.f * mesh->halfSize().y, 1e-5},
                {scene.wallHeight, mesh->wallHeight(), 1e-5}},
               "scene dimensions come from mesh");
    expectEqual(scene.linearShadows, 1, "linear shadows flag propagates");
    expect(scene.altars[gpu::startSite].radius > 0.f, "start altar is packed when object state matches");
    expect(scene.altars[gpu::goalSite].radius > 0.f, "goal altar is packed when object state matches");
    expect(scene.altars[gpu::startSite].runes != glm::uvec2(0), "rune phrase is packed for start altar");

    // Truncated or synthetic WorldFrame must not crash or read out of bounds.
    WorldFrame shortWorld;
    shortWorld.ball.position = {0, 0, ballRadius};
    const FrameScene shortFrame{drawing, shortWorld, view, {}, 2};
    const auto safeScene = makeSceneData({800, 600}, shortFrame, camera, passes,
                                         drawing.altars.visuals(mesh->objects(), shortWorld));
    expectEqual(safeScene.altars[gpu::goalSite].radius, 0.f, "missing goal state leaves zero altar radius");
    const auto hidden = drawing.altars.visuals(mesh->objects(), shortWorld);
    expect(!hidden[gpu::goalSite] && !hidden[gpu::firstCheckpointSite],
           "Missing state hides both the altar and its beacon");
    const auto checkpoint = altarIndices(mesh->objects(), AltarKind::Checkpoint).front();
    world.objects[checkpoint].hold = .5f;
    const auto holding = drawing.altars.visuals(mesh->objects(), world);
    expect(holding[gpu::firstCheckpointSite]->beaconProgress == .5f &&
               holding[gpu::firstCheckpointSite]->progress == .5f,
           "The same capture progress drives the runes and beacon");
    world.respawnObject = checkpoint;
    const auto active = drawing.altars.visuals(mesh->objects(), world);
    expect(active[gpu::firstCheckpointSite]->beaconProgress == 1.f &&
               active[gpu::firstCheckpointSite]->progress == 1.f,
           "The active checkpoint is bright in both visual passes");

    expect(ballAboveLava(shortWorld), "ball at floor height is above lava");
    shortWorld.ball.position.z = lavaHeight - ballRadius - .01f;
    expect(!ballAboveLava(shortWorld), "ball below lava depth is reported as submerged");
}
} // namespace vt::checks

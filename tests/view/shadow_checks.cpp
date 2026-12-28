#include "camera_projection.h"
#include "play/simulation.h"
#include "view_checks.h"
#include <algorithm>
#include <cmath>
#include <glm/geometric.hpp>

namespace vt::checks
{
void shadowChecks()
{
    LevelDefinition level;
    level.layout.halfSize = {16, 20};
    for (const auto mode : {CameraMode::TiltBoard, CameraMode::BehindGlass})
    {
        WorldFrame world;
        world.ball.position = {0, 17, ballRadius};
        const BoardView close{mode, 1.9f, {}};
        const auto camera = makeBoardCamera(9.f / 7, level.layout, level.physics.terrain, world, close);
        const auto shadow = makeShadowProjection(camera, level.layout, level.physics.terrain, world);
        const auto wide =
            makeBoardCamera(9.f / 7, level.layout, level.physics.terrain, world, {mode, 1.f, {}});
        expect(shadow.texelSize <
                   makeShadowProjection(wide, level.layout, level.physics.terrain, world).texelSize,
               "close zoom spends more shadow texels on the visible floor");

        const glm::vec3 caster(0, level.layout.halfSize.y, level.layout.wallHeight);
        const auto receiver = caster - camera.lightDirection * (caster.z / camera.lightDirection.z);
        expect(std::abs(project(camera, caster).y) > 1 && std::abs(project(camera, receiver).y) < 1,
               "north wall is off screen but casts onto visible floor");
        const auto toLight = shadow.viewProjection * camera.board;
        const auto a = toLight * glm::vec4(caster, 1);
        const auto b = toLight * glm::vec4(receiver, 1);
        expect(near(a.x, b.x) && near(a.y, b.y) && std::abs(a.x) < 1 && std::abs(a.y) < 1 && a.z > 0 &&
                   a.z < b.z && b.z < 1,
               "off-screen caster and receiver share light coordinates with ordered depths");

        // Project the ground hit of a camera edge, then step beyond it.
        for (const float x : {-1.f, 1.f})
        {
            const auto ray = unprojectNear(camera, {x, 0}) - camera.eye;
            const auto edge = camera.eye - ray * (camera.eye.z / ray.z);
            const glm::vec3 patch = edge + glm::vec3(.8f * x, 0, 0);
            const auto clip = shadow.viewProjection * glm::vec4(patch, 1);
            expect(std::abs(project(camera, patch).x) > 1 &&
                       std::max(std::abs(clip.x), std::abs(clip.y)) < .94f,
                   "offscreen bounce patch lies inside the full sunlight region");
        }

        world.ball.position.x += .013f;
        const auto shifted = makeBoardCamera(9.f / 7, level.layout, level.physics.terrain, world, close);
        const auto moved = makeShadowProjection(shifted, level.layout, level.physics.terrain, world);
        const glm::vec2 delta =
            glm::vec2(moved.viewProjection[3] - shadow.viewProjection[3]) * (.5f * shadowSize);
        expect(near(moved.texelSize, shadow.texelSize) && glm::length(delta - glm::round(delta)) < .002f,
               "camera translation shifts the shadow grid by integer texels");

        world.ball.position = {0, 0, ballRadius};
        for (const auto tilt : {glm::vec2(0), glm::vec2(-.4f, .4f), glm::vec2(1, 0)})
            for (float aspect : {.45f, 1.f, 2.4f})
                for (float zoom : {minBoardZoom, maxBoardZoom})
                {
                    world.tiltRadians = tilt;
                    const auto view = makeBoardCamera(aspect, level.layout, level.physics.terrain, world,
                                                      {mode, zoom, tilt});
                    const auto map = makeShadowProjection(view, level.layout, level.physics.terrain, world);
                    const auto matrix = map.viewProjection * view.board;
                    bool covered = true;
                    int visible = 0;
                    for (float z : {lavaHeight, 0.f, level.layout.wallHeight})
                        for (int x = -16; x <= 16; ++x)
                            for (int y = -20; y <= 20; ++y)
                            {
                                const glm::vec3 point(x, y, z);
                                const auto ndc = project(view, point);
                                if (std::abs(ndc.x) > 1 || std::abs(ndc.y) > 1 || ndc.z < 0 || ndc.z > 1)
                                    continue;
                                ++visible;
                                const auto uv = matrix * glm::vec4(point, 1);
                                covered &=
                                    std::max(std::abs(uv.x), std::abs(uv.y)) <= 1.f - 6.f / shadowSize &&
                                    uv.z > 0 && uv.z < 1;
                            }
                    expect(visible > 0 && covered,
                           "visible receivers include space for the entire PCF kernel");
                }
    }
}
} // namespace vt::checks

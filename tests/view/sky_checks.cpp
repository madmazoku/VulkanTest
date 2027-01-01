#include "board/mesh.h"
#include "camera_projection.h"
#include "play/simulation.h"
#include "view/lava_light.h"
#include "view/sky_motion.h"
#include "view_checks.h"
#include <cmath>
#include <glm/geometric.hpp>
#include <limits>

namespace vt::checks
{
void skyChecks()
{
    const auto start = makeSkyMotion(0, 1);
    const auto quarter = makeSkyMotion(225, 1);
    const auto turn = makeSkyMotion(900, 1);
    expect(near(start.spin.x, 1) && near(start.spin.y, 0) && near(quarter.spin.y, 1) &&
               glm::length(turn.spin - start.spin) < 1e-5f,
           "the spiral disk rotates once in 15 minutes");
    for (const auto invalid : {makeSkyMotion(-5.f, 1.f), makeSkyMotion(NAN, 1.f), makeSkyMotion(6.f, 0.f),
                               makeSkyMotion(6.f, INFINITY)})
        expect(invalid.spin == glm::vec2(1, 0) && invalid.drift == 0 && invalid.meteorLight == 0 &&
                   invalid.meteorHead == glm::vec2(0) && invalid.meteorDirection == glm::vec2(0),
               "invalid sky inputs return finite neutral motion");
    const auto longSession = makeSkyMotion(std::numeric_limits<float>::max(), 1.f);
    expect(std::isfinite(longSession.spin.x) && std::isfinite(longSession.spin.y) &&
               longSession.drift >= 0.f && longSession.drift < 100.f,
           "sky time and meteor slots remain bounded without integer overflow");
    const auto before = makeSkyMotion(5.9f, 1);
    const auto after = makeSkyMotion(6.1f, 1);
    expect(before.meteorLight > .9f && after.meteorLight > .9f &&
               glm::dot(after.meteorHead - before.meteorHead, before.meteorDirection) > 0 &&
               near(glm::length(before.meteorDirection), 1),
           "the first meteor travels along its trail in the preview");
    for (float aspect : {.45f, 1.f, 2.2f})
    {
        int count = 0, last = -1;
        float prev = 0;
        for (int frame = 0; frame < 32 * 60 * 8; ++frame)
        {
            const auto sky = makeSkyMotion(float(frame) / 60.f, aspect);
            if (sky.meteorLight > 0)
            {
                expect(sky.meteorLight <= 1 && std::abs(sky.meteorHead.x) < .5f * aspect &&
                           std::abs(sky.meteorHead.y) < .5f,
                       "meteor crosses the screen within the viewport");
                if (prev == 0)
                {
                    expect(last < 0 || (frame - last >= 20 * 60 && frame - last <= 44 * 60),
                           "meteor interval");
                    last = frame;
                    ++count;
                }
            }
            expect(std::abs(prev - sky.meteorLight) < .1f, "meteor fades in and out without popping");
            prev = sky.meteorLight;
        }
        expectEqual(count, 8, "one meteor per interval, regardless of aspect");
    }
}

void convectionChecks()
{
    const BoardMesh mesh{LevelDefinition{}};
    WorldFrame world;
    world.ball.position = {0, 0, ballRadius};
    const glm::vec3 mouth{.42f, -.81f, .17f};
    constexpr float radius = 1.f;
    const auto source = [&](glm::vec3 p)
    {
        return HeatSource{
            p,          radius, radius, radius, p.z, lavaHeight, glm::vec2(p) - radius, glm::vec2(p) + radius,
            lavaHeight, 0};
    };
    for (const auto tilt : {glm::vec2(0), glm::vec2(-.4f, .4f), glm::vec2(1, 0)})
    {
        world.tiltRadians = tilt;
        const auto column = makeHeatColumn(tilt);
        const auto tilted = makeBoardCamera(1, mesh, world, {});
        const auto roomRise = glm::mat3(tilted.board) * column.rise;
        expect(glm::distance(roomRise, glm::vec3(0, 0, 1.2f)) < .0001f,
               "air rises vertically in the room even on a tilted board");
        for (const auto mode : {CameraMode::TiltBoard, CameraMode::BehindGlass})
            for (float aspect : {.45f, 2.4f})
            {
                const auto view = makeBoardCamera(aspect, mesh, world, {mode, 1.9f, {-.35f, .25f}});
                const auto matrix = view.viewProjection * view.board;
                const auto bounds = heatBounds(matrix, source(mouth), column);
                const glm::mat4 inverse = glm::inverse(glm::dmat4(matrix));
                const auto clip = project(view, mouth);
                const auto recovered = inverse * glm::vec4(clip, 1);
                expect(glm::distance(mouth, glm::vec3(recovered) / recovered.w) < .001f,
                       "scene depth recovers the pit mouth above the nominal floor");
                for (float h : {0.f, .5f, 1.f})
                    for (float x : {-1.f, 0.f, 1.f})
                    {
                        const auto point =
                            mouth + h * column.rise + glm::vec3(x * (radius + h * column.spread), 0, 0);
                        const auto p = project(view, point);
                        if (std::abs(p.x) <= 1 && std::abs(p.y) <= 1)
                            expect(p.x >= bounds.x && p.y >= bounds.y && p.x <= bounds.z && p.y <= bounds.w,
                                   "the heat scissor includes the expanding plume");
                    }
            }
    }
    world.tiltRadians = {};
    const auto view = makeBoardCamera(1, mesh, world, {});
    const auto bounds = heatBounds(view.viewProjection, source({30, 0, 0}), makeHeatColumn({}));
    expectEqual(bounds.x, bounds.z, "an offscreen heat column needs no pixels");
}
} // namespace vt::checks

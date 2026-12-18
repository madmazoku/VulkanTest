#include "board_camera.h"
#include "board_simulation.h"
#include "pinch_zoom.h"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/trigonometric.hpp>
#include <limits>

namespace
{
int failures = 0;
void check(bool ok, const char* message)
{
    if (!ok)
    {
        std::fprintf(stderr, "FAIL: %s\n", message);
        ++failures;
    }
}
bool near(float a, float b)
{
    return std::abs(a - b) < 1e-4f;
}
glm::vec3 project(const vt::BoardCamera& camera, glm::vec3 position)
{
    const auto clip = camera.viewProjection * camera.board * glm::vec4(position, 1);
    return glm::vec3(clip) / clip.w;
}

glm::vec3 unprojectNear(const vt::BoardCamera& camera, glm::vec2 position)
{
    const auto point = glm::inverse(camera.viewProjection) * glm::vec4(position, 0, 1);
    return glm::vec3(point) / point.w;
}

void skyChecks()
{
    using namespace vt;
    const auto start = makeSkyMotion(0, 1);
    const auto quarter = makeSkyMotion(225, 1);
    const auto turn = makeSkyMotion(900, 1);
    check(near(start.spin.x, 1) && near(start.spin.y, 0) && near(quarter.spin.y, 1) &&
              glm::length(turn.spin - start.spin) < 1e-5f,
          "the spiral disk rotates once in 15 minutes");
    for (const auto invalid : {makeSkyMotion(-5.f, 1.f), makeSkyMotion(NAN, 1.f), makeSkyMotion(6.f, 0.f),
                               makeSkyMotion(6.f, INFINITY)})
        check(invalid.spin == glm::vec2(1, 0) && invalid.drift == 0 && invalid.meteorLight == 0 &&
                  invalid.meteorHead == glm::vec2(0) && invalid.meteorDirection == glm::vec2(0),
              "invalid sky inputs return finite neutral motion");
    const auto longSession = makeSkyMotion(std::numeric_limits<float>::max(), 1.f);
    check(std::isfinite(longSession.spin.x) && std::isfinite(longSession.spin.y) &&
              longSession.drift >= 0.f && longSession.drift < 100.f,
          "sky time and meteor slots remain bounded without integer overflow");
    const auto before = makeSkyMotion(5.9f, 1);
    const auto after = makeSkyMotion(6.1f, 1);
    check(before.meteorLight > .9f && after.meteorLight > .9f &&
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
                check(sky.meteorLight <= 1 && std::abs(sky.meteorHead.x) < .5f * aspect &&
                          std::abs(sky.meteorHead.y) < .5f,
                      "meteor crosses the screen within the viewport");
                if (prev == 0)
                {
                    check(last < 0 || (frame - last >= 20 * 60 && frame - last <= 44 * 60),
                          "meteor interval");
                    last = frame;
                    ++count;
                }
            }
            check(std::abs(prev - sky.meteorLight) < .1f, "meteor fades in and out without popping");
            prev = sky.meteorLight;
        }
        check(count == 8, "one meteor per interval, regardless of aspect");
    }
}

void cameraChecks()
{
    using namespace vt;
    check(near(defaultBoardZoom(720, 1280), 1.25f) && near(defaultBoardZoom(1280, 720), 1.f) &&
              near(defaultBoardZoom(720, 720), 1.f),
          "initial framing follows portrait or landscape viewport");
    for (auto screen : {DisplayLocation::Unknown, DisplayLocation::External, DisplayLocation::BuiltIn})
    {
        for (bool builtIn : {false, true})
        {
            check((resolveCamera(CameraChoice::Auto, builtIn, screen) == CameraMode::BehindGlass) ==
                      (builtIn && screen == DisplayLocation::BuiltIn),
                  "automatic camera truth table");
            check(resolveCamera(CameraChoice::BehindGlass, builtIn, screen) == CameraMode::BehindGlass &&
                      resolveCamera(CameraChoice::TiltBoard, builtIn, screen) == CameraMode::TiltBoard,
                  "manual camera selection wins independently of input and display");
        }
    }
    LevelDefinition level;
    WorldFrame world;
    const glm::vec3 ball{1.4f, -2.2f, level.ball.radius};
    world.ball.position = ball;
    world.tiltRadians = {0.25f, -0.35f};
    for (float aspect : {0.45f, 1.0f, 1.78f})
    {
        for (float zoom : {0.65f, 1.0f, 1.9f})
        {
            const auto flat = makeBoardCamera(aspect, level, world, {CameraMode::BehindGlass, zoom, {}});
            const auto external = makeBoardCamera(aspect, level, world, {CameraMode::TiltBoard, zoom, {}});
            for (const auto& camera : {flat, external})
            {
                const auto center = project(camera, ball);
                check(near(center.x, 0) && near(center.y, 0) && center.z > 0 && center.z < 1,
                      "ball centered in neutral glass and in tilt-board mode");
            }
            check(flat.board == glm::mat4(1) && external.board != glm::mat4(1),
                  "only tilt-board rotates the geometry");
            check(near(flat.eye.x, ball.x) && near(flat.eye.y, ball.y), "neutral glass looks straight down");
            const glm::vec3 target = glm::vec3(external.board * glm::vec4(ball, 1));
            check(near(external.eye.x, target.x) && near(external.eye.y, target.y) &&
                      external.eye.z > target.z,
                  "tilt-board looks down the world Z axis through the ball");

            const auto screenCenter = unprojectNear(flat, {0, 0});
            const auto glassCorner = unprojectNear(flat, {1, -1});
            check(near(screenCenter.x, ball.x) && near(screenCenter.y, ball.y) &&
                      near(screenCenter.z, boardGlassHeight(level)) && screenCenter.z > level.wallHeight &&
                      screenCenter.z > 2 * level.ball.radius,
                  "the aperture is centered over the ball on the shared glass plane");
            for (float angle : {glm::radians(15.0f), glm::radians(30.0f)})
            {
                const auto lean =
                    makeBoardCamera(aspect, level, world, {CameraMode::BehindGlass, zoom, {angle, angle}});
                const auto opposite =
                    makeBoardCamera(aspect, level, world, {CameraMode::BehindGlass, zoom, {-angle, -angle}});
                check(lean.board == glm::mat4(1), "physical tilt leaves the floor parallel to the screen");
                const auto eye = lean.eye - screenCenter;
                check(near(std::atan2(-eye.x, eye.z), angle) && near(std::atan2(-eye.y, eye.z), angle),
                      "both physical angles are reproduced without scaling");
                check(glm::length(lean.skyOffset) > .01f &&
                          glm::length(lean.skyOffset + opposite.skyOffset) < .0001f &&
                          flat.skyOffset == glm::vec2(0) && external.skyOffset == glm::vec2(0),
                      "sky parallax follows physical tilt in the glass view and is stationary in the "
                      "external view");
                const auto pinned = project(lean, glassCorner);
                check(near(pinned.x, 1) && near(pinned.y, -1) && near(pinned.z, 0),
                      "tilt preserves the fixed glass aperture in Vulkan clip space");

                const auto topOfWall = project(lean, {glm::vec2(ball), level.wallHeight});
                const auto floor = project(lean, {glm::vec2(ball), 0});
                const auto center = project(lean, ball);
                const auto reverse = project(opposite, ball);
                check(floor.x < center.x && center.x < topOfWall.x && floor.y > center.y &&
                          center.y > topOfWall.y,
                      "deeper surfaces move farther across the viewport");
                check(near(center.x, -reverse.x) && near(center.y, -reverse.y) && center.z > 0 &&
                          center.z < 1,
                      "reversing physical tilt reverses the ball's screen displacement");
                check(project(lean, ball + glm::vec3(0, 1, 0)).y < center.y, "board north stays up");
            }
        }
    }

    // Room light direction must stay anchored to the room when the device tilts in BehindGlass mode.
    const auto neutralGlass = makeBoardCamera(1, level, world, {CameraMode::BehindGlass, 1, {}});
    const auto neutralTilt = makeBoardCamera(1, level, world, {CameraMode::TiltBoard, 1, {}});
    check(near(glm::length(neutralGlass.lightDirection), 1.0f) &&
              glm::distance(neutralGlass.lightDirection, neutralTilt.lightDirection) < 1e-4f,
          "neutral glass and tilt-board share the same room light direction");
    const glm::vec3 vertical(0, 0, 1);
    check(glm::distance(neutralGlass.roomUp, vertical) < 1e-4f &&
              glm::distance(neutralTilt.roomUp, vertical) < 1e-4f,
          "ambient light is vertical in a level room");
    for (glm::vec2 tilt : {glm::vec2(glm::radians(25.0f), 0), glm::vec2(0, glm::radians(-20.0f)),
                           glm::vec2(glm::radians(18.0f), glm::radians(-14.0f))})
    {
        WorldFrame tilted = world;
        tilted.tiltRadians = tilt;
        const auto glass = makeBoardCamera(1, level, tilted, {CameraMode::BehindGlass, 1, tilt});
        const auto tiltBoard = makeBoardCamera(1, level, tilted, {CameraMode::TiltBoard, 1, tilt});
        const glm::vec3 expectedDeviceLight =
            glm::vec3(glm::inverse(tiltBoard.board) * glm::vec4(tiltBoard.lightDirection, 0));
        check(glm::distance(glass.lightDirection, expectedDeviceLight) < 1e-4f,
              "BehindGlass light direction matches the inverse device tilt in room space");
        check(near(glm::dot(glass.lightDirection, glass.lightUp),
                   glm::dot(tiltBoard.lightDirection, tiltBoard.lightUp)),
              "BehindGlass lightUp preserves the light-to-up angle under any device tilt");
        check(glm::distance(tiltBoard.roomUp, vertical) < 1e-4f &&
                  glm::distance(glm::mat3(tiltBoard.board) * glass.roomUp, vertical) < 1e-4f,
              "ambient light stays upright in the room for both cameras");
        const auto physical = makeBoardCamera(1, level, world, {CameraMode::BehindGlass, 1.9f, tilt});
        check(glm::distance(physical.roomUp, glass.roomUp) < 1e-4f,
              "glass fill follows the physical device tilt independently of zoom and simulated tilt");
    }

    WorldFrame centered = world;
    centered.ball.position.y = 0;
    constexpr float pitch = glm::radians(30.0f);
    const auto forward =
        makeBoardCamera(0.45f, level, centered, {CameraMode::BehindGlass, 1.25f, {0, pitch}});
    const auto backward =
        makeBoardCamera(0.45f, level, centered, {CameraMode::BehindGlass, 1.25f, {0, -pitch}});
    for (float z : {0.0f, level.wallHeight})
    {
        const auto farWall = project(forward, {centered.ball.position.x, level.halfSize.y, z});
        const auto nearWall = project(backward, {centered.ball.position.x, -level.halfSize.y, z});
        check(near(farWall.x, nearWall.x) && near(farWall.y, -nearWall.y) && near(farWall.z, nearWall.z),
              "opposite pitch mirrors the north and south walls at both heights");
    }

    for (float angle : {glm::radians(10.0f), glm::radians(30.0f)})
    {
        centered.tiltRadians = {0, angle};
        const auto forwardTilt = makeBoardCamera(1.78f, level, centered, {CameraMode::TiltBoard, 1, {}});
        centered.tiltRadians = {0, -angle};
        const auto backwardTilt = makeBoardCamera(1.78f, level, centered, {CameraMode::TiltBoard, 1, {}});
        for (float height : {0.0f, level.wallHeight})
        {
            const auto farWall = project(forwardTilt, {centered.ball.position.x, level.halfSize.y, height});
            const auto nearWall =
                project(backwardTilt, {centered.ball.position.x, -level.halfSize.y, height});
            check(near(farWall.x, nearWall.x) && near(farWall.y, -nearWall.y) && near(farWall.z, nearWall.z),
                  "equal and opposite board pitch gives mirrored wall projections");
        }
    }

    auto hill = makePrototypeLevel();
    hill.terrain.relief = 2.f;
    hill.wallHeight = 1.25f;
    hill.ball.radius = .60f;
    const float summit = standardBallRadius + hill.startHeight;
    check(near(boardGlassHeight(hill), summit + 3.f * hill.ball.radius),
          "Glass clears a ball on a start hill at the highest terrain elevation");

    hill.wallHeight = .42f;
    hill.ball.radius = .05f;
    WorldFrame closeUp;
    closeUp.ball.position = {0, 0, hill.ball.radius};
    closeUp.tiltRadians = {0, -glm::radians(60.f)};
    const auto tilted = makeBoardCamera(1.f, hill, closeUp, {CameraMode::TiltBoard, 1.9f, {}});
    for (float y : {-1.f, 1.f})
    {
        const auto edge = glm::inverse(tilted.board) * glm::vec4(unprojectNear(tilted, {0, y}), 1);
        check(edge.z > summit, "Tilt camera near plane clears the combined hill and relief");
    }

    auto tall = level;
    tall.wallHeight = 6 * level.ball.radius; // Three ball diameters.
    const auto tallBoard =
        makeBoardCamera(0.45f, tall, world, {CameraMode::BehindGlass, 1.9f, {0.52f, -0.52f}});
    check(unprojectNear(tallBoard, {0, 0}).z > tall.wallHeight &&
              project(tallBoard, {glm::vec2(ball), tall.wallHeight}).z > 0,
          "the entire tall wall fits below the glass at maximum zoom");
    const auto nearEdgeOn =
        makeBoardCamera(0.45f, tall, world, {CameraMode::BehindGlass, 1.9f, {1.55f, 1.55f}});
    const auto projected = project(nearEdgeOn, ball);
    check(std::isfinite(projected.x) && std::isfinite(projected.y) && projected.z > 0 && projected.z < 1,
          "near edge-on sensor input still yields a valid camera");

    auto airborne = world;
    airborne.ball.position.z = level.wallHeight + .6f;
    const BoardView tiltedGlass{CameraMode::BehindGlass, 1.9f, {0, .5f}};
    const auto beforeBounce = makeBoardCamera(.45f, level, world, tiltedGlass);
    const auto duringBounce = makeBoardCamera(.45f, level, airborne, tiltedGlass);
    const auto ballTop = project(duringBounce, airborne.ball.position + glm::vec3(0, 0, level.ball.radius));
    const auto floorBefore = project(beforeBounce, {glm::vec2(ball), 0});
    const auto floorDuring = project(duringBounce, {glm::vec2(ball), 0});
    check(ballTop.z > 0 && ballTop.z < 1 && near(floorBefore.x, floorDuring.x) &&
              near(floorBefore.y, floorDuring.y),
          "high bounce stays visible without shifting the glass projection on the floor");

    auto hop = world;
    hop.tiltRadians = {};
    for (const auto mode : {CameraMode::BehindGlass, CameraMode::TiltBoard})
    {
        hop.ball.position = ball;
        hop.riseAboveSupport = 0;
        const auto grounded = makeBoardCamera(.47f, level, hop, {mode, 1.25f, {}});
        hop.riseAboveSupport = level.ball.radius;
        hop.ball.position.z += hop.riseAboveSupport;
        const auto lifted = makeBoardCamera(.47f, level, hop, {mode, 1.25f, {}});
        const glm::vec3 floorPoint = {ball.x + 1, ball.y, 0};
        const auto light = lifted.lightDirection;
        const glm::vec3 shadowShift = -glm::vec3(glm::vec2(light) / light.z, 0) * hop.riseAboveSupport;
        const auto shadowTravel = project(lifted, floorPoint + shadowShift) - project(grounded, floorPoint);
        check(glm::distance(project(grounded, floorPoint), project(lifted, floorPoint)) < .0001f &&
                  std::abs(shadowTravel.x) * 540.f > 15.f,
              "a one-radius hop keeps the floor fixed and moves the shadow visibly at phone resolution");
    }

    auto small = makePrototypeLevel();
    small.ball.radius = .15f;
    WorldFrame againstBoard;
    againstBoard.ball.position = {0, small.halfSize.y - 2.f, small.ball.radius};
    againstBoard.tiltRadians = {0, -glm::radians(60.f)};
    const auto uphillView = makeBoardCamera(1.3f, small, againstBoard, {CameraMode::TiltBoard, 1.9f, {}});
    const auto wallFace = project(uphillView, {0, small.halfSize.y, 1.48f});
    check(wallFace.z > 0 && wallFace.z < 1 && std::abs(wallFace.y) < 1,
          "full tilt and closest zoom preserve the nearby uphill wall in the visible frame");

    const auto far = makeBoardCamera(1, level, world, {CameraMode::BehindGlass, .65f, {}});
    const auto close = makeBoardCamera(1, level, world, {CameraMode::BehindGlass, 1.9f, {}});
    const float farSize = project(far, ball + glm::vec3(1, 0, 0)).x;
    const float closeSize = project(close, ball + glm::vec3(1, 0, 0)).x;
    check(close.eye.z < far.eye.z && near(closeSize / farSize, 1.9f / .65f),
          "zoom changes viewing distance and preserves the neutral framing scale");

    auto larger = level;
    larger.halfSize *= 2;
    larger.start *= 2;
    for (auto cameraMode : {CameraMode::BehindGlass, CameraMode::TiltBoard})
    {
        const auto base = makeBoardCamera(.45f, level, world, {cameraMode, 1.25f, {}});
        const auto expanded = makeBoardCamera(.45f, larger, world, {cameraMode, 1.25f, {}});
        check(base.viewProjection == expanded.viewProjection,
              "level dimensions must not change ball framing");
        auto live = world;
        live.ball.position.z = lavaHeight + level.ball.radius;
        const BoardView view{cameraMode, 1.25f, {.2f, -.1f}};
        auto withShaft = larger;
        withShaft.holes.push_back({glm::vec2(ball), .8f});
        const auto atContact = makeBoardCamera(.45f, larger, live, view);
        check(atContact.viewProjection == makeBoardCamera(.45f, withShaft, live, view).viewProjection,
              "a shaft does not change the camera while the ball is alive");
        if (cameraMode == CameraMode::TiltBoard)
            check(glm::length(glm::vec2(project(atContact, live.ball.position))) < .0001f,
                  "the live ball stays centered even below the mouth of the shaft");
        live.falling = true;
        live.fallOrigin = live.ball.position;
        live.ball.position += glm::vec3(1.0f, -.6f, -1.0f);
        check(atContact.viewProjection == makeBoardCamera(.45f, withShaft, live, view).viewProjection,
              "the camera remains at the 3D contact pose as the lost ball sinks");
    }
}

void convectionChecks()
{
    using namespace vt;
    LevelDefinition level;
    WorldFrame world;
    world.ball.position = {0, 0, level.ball.radius};
    const glm::vec3 mouth{.42f, -.81f, .17f};
    constexpr float radius = 1.f;
    for (const auto tilt : {glm::vec2(0), glm::vec2(-.4f, .4f), glm::vec2(1, 0)})
    {
        world.tiltRadians = tilt;
        const auto column = makeHeatColumn(tilt);
        const auto tilted = makeBoardCamera(1, level, world, {});
        const auto roomRise = glm::mat3(tilted.board) * column.rise;
        check(glm::distance(roomRise, glm::vec3(0, 0, 3 * standardBallRadius)) < .0001f,
              "air rises vertically in the room even on a tilted board");
        for (const auto mode : {CameraMode::TiltBoard, CameraMode::BehindGlass})
            for (float aspect : {.45f, 2.4f})
            {
                const auto view = makeBoardCamera(aspect, level, world, {mode, 1.9f, {-.35f, .25f}});
                const auto matrix = view.viewProjection * view.board;
                const auto bounds = heatBounds(matrix, mouth, radius, column);
                const glm::mat4 inverse = glm::inverse(glm::dmat4(matrix));
                const auto clip = project(view, mouth);
                const auto recovered = inverse * glm::vec4(clip, 1);
                check(glm::distance(mouth, glm::vec3(recovered) / recovered.w) < .001f,
                      "scene depth recovers the pit mouth above the nominal floor");
                for (float h : {0.f, .5f, 1.f})
                    for (float x : {-1.f, 0.f, 1.f})
                    {
                        const auto point =
                            mouth + h * column.rise + glm::vec3(x * (radius + h * column.spread), 0, 0);
                        const auto p = project(view, point);
                        if (std::abs(p.x) <= 1 && std::abs(p.y) <= 1)
                            check(p.x >= bounds.x && p.y >= bounds.y && p.x <= bounds.z && p.y <= bounds.w,
                                  "the heat scissor includes the expanding plume");
                    }
            }
    }
    world.tiltRadians = {};
    const auto view = makeBoardCamera(1, level, world, {});
    const auto bounds = heatBounds(view.viewProjection, {30, 0, 0}, radius, makeHeatColumn({}));
    check(bounds.x == bounds.z, "an offscreen heat column needs no pixels");
}

void shadowChecks()
{
    using namespace vt;
    LevelDefinition level;
    level.halfSize = {16, 20};
    for (const auto mode : {CameraMode::TiltBoard, CameraMode::BehindGlass})
    {
        WorldFrame world;
        world.ball.position = {0, 17, level.ball.radius};
        const BoardView close{mode, 1.9f, {}};
        const auto camera = makeBoardCamera(9.f / 7, level, world, close);
        const auto shadow = makeShadowProjection(camera, level, world);
        const auto wide = makeBoardCamera(9.f / 7, level, world, {mode, 1.f, {}});
        check(shadow.texelSize < makeShadowProjection(wide, level, world).texelSize,
              "close zoom spends more shadow texels on the visible floor");

        const glm::vec3 caster(0, level.halfSize.y, level.wallHeight);
        const auto receiver = caster - camera.lightDirection * (caster.z / camera.lightDirection.z);
        check(std::abs(project(camera, caster).y) > 1 && std::abs(project(camera, receiver).y) < 1,
              "north wall is off screen but casts onto visible floor");
        const auto toLight = shadow.viewProjection * camera.board;
        const auto a = toLight * glm::vec4(caster, 1);
        const auto b = toLight * glm::vec4(receiver, 1);
        check(near(a.x, b.x) && near(a.y, b.y) && std::abs(a.x) < 1 && std::abs(a.y) < 1 && a.z > 0 &&
                  a.z < b.z && b.z < 1,
              "off-screen caster and receiver share light coordinates with ordered depths");

        // Project the ground hit of a camera edge, then step beyond it.
        for (const float x : {-1.f, 1.f})
        {
            const auto ray = unprojectNear(camera, {x, 0}) - camera.eye;
            const auto edge = camera.eye - ray * (camera.eye.z / ray.z);
            const glm::vec3 patch = edge + glm::vec3(.8f * x, 0, 0);
            const auto clip = shadow.viewProjection * glm::vec4(patch, 1);
            check(std::abs(project(camera, patch).x) > 1 &&
                      std::max(std::abs(clip.x), std::abs(clip.y)) < .94f,
                  "offscreen bounce patch lies inside the full sunlight region");
        }

        world.ball.position.x += .013f;
        const auto shifted = makeBoardCamera(9.f / 7, level, world, close);
        const auto moved = makeShadowProjection(shifted, level, world);
        const glm::vec2 delta =
            glm::vec2(moved.viewProjection[3] - shadow.viewProjection[3]) * (.5f * shadowSize);
        check(near(moved.texelSize, shadow.texelSize) && glm::length(delta - glm::round(delta)) < .002f,
              "camera translation shifts the shadow grid by integer texels");

        world.ball.position = {0, 0, level.ball.radius};
        for (const auto tilt : {glm::vec2(0), glm::vec2(-.4f, .4f), glm::vec2(1, 0)})
            for (float aspect : {.45f, 1.f, 2.4f})
                for (float zoom : {.65f, 1.9f})
                {
                    world.tiltRadians = tilt;
                    const auto view = makeBoardCamera(aspect, level, world, {mode, zoom, tilt});
                    const auto map = makeShadowProjection(view, level, world);
                    const auto matrix = map.viewProjection * view.board;
                    bool covered = true;
                    int visible = 0;
                    for (float z : {lavaHeight, 0.f, level.wallHeight})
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
                    check(visible > 0 && covered,
                          "visible receivers include space for the entire PCF kernel");
                }
    }
}

void pinchChecks()
{
    vt::PinchZoom p;
    p.down(1, 10, {0, 0}, true);
    p.move(1, 10, {5, 0});
    check(near(p.takeFactor(), 1), "one finger cannot zoom");
    p.down(1, 11, {105, 0}, true);
    check(near(p.takeFactor(), 1), "second touch establishes a baseline without jumping");
    p.move(1, 11, {205, 0});
    check(near(p.takeFactor(), 2) && near(p.takeFactor(), 1), "spread doubles zoom exactly once");
    p.move(1, 11, {105, 0});
    p.up(1, 11, false);
    check(near(p.takeFactor(), .5f), "completed inward gesture still delivers its final change");
    p.down(1, 12, {105, 0}, true);
    p.move(1, 12, {205, 0});
    check(near(p.takeFactor(), 1), "replacing a lifted finger requires a fresh gesture");
    p.reset();
    p.down(1, 1, {0, 0}, false);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    check(near(p.takeFactor(), 1), "gesture starting on UI cannot zoom");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(2, 2, {0, 100}, true);
    p.move(2, 2, {0, 200});
    check(near(p.takeFactor(), 1), "fingers on separate touchscreens cannot pair");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    p.down(1, 3, {0, 150}, true);
    p.up(1, 3, false);
    p.move(1, 2, {0, 300});
    check(near(p.takeFactor(), 1), "third finger cancels the sequence until all fingers lift");
    p.reset();
    p.down(1, 1, {0, 0}, true);
    p.down(1, 2, {0, 100}, true);
    p.move(1, 2, {0, 200});
    p.up(1, 1, true);
    check(near(p.takeFactor(), 1), "OS cancellation discards pending zoom");
    p.reset();
    p.move(1, 2, {0, 300});
    check(near(p.takeFactor(), 1), "focus/menu reset clears contacts");
}
} // namespace
int main()
{
    cameraChecks();
    skyChecks();
    convectionChecks();
    shadowChecks();
    pinchChecks();
    std::printf("Camera checks: %s\n", failures ? "FAILED" : "passed");
    return failures ? 1 : 0;
}

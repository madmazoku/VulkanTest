#include "board/mesh.h"
#include "camera_projection.h"
#include "play/simulation.h"
#include "view_checks.h"
#include <cmath>
#include <glm/geometric.hpp>
#include <glm/trigonometric.hpp>
#include <limits>

namespace vt::checks
{
namespace
{
// A ball away from the center of a tilted board.
WorldFrame tiltedWorld()
{
    WorldFrame world;
    world.ball.position = {1.4f, -2.2f, ballRadius};
    world.tiltRadians = {0.25f, -0.35f};
    return world;
}
} // namespace

void cameraChoiceChecks()
{
    expectNear({{defaultBoardZoom(720, 1280), 1.25f},
                {defaultBoardZoom(1280, 720), 1.f},
                {defaultBoardZoom(720, 720), 1.f}},
               "initial framing follows portrait or landscape viewport");
    for (auto screen : {DisplayLocation::Unknown, DisplayLocation::External, DisplayLocation::BuiltIn})
    {
        for (bool builtIn : {false, true})
        {
            expect((resolveCamera(CameraChoice::Auto, builtIn, screen) == CameraMode::BehindGlass) ==
                       (builtIn && screen == DisplayLocation::BuiltIn),
                   "automatic camera truth table");
            expect(resolveCamera(CameraChoice::BehindGlass, builtIn, screen) == CameraMode::BehindGlass &&
                       resolveCamera(CameraChoice::TiltBoard, builtIn, screen) == CameraMode::TiltBoard,
                   "manual camera selection wins independently of input and display");
        }
    }
}

void framingChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    for (float aspect : {0.45f, 1.0f, 1.78f})
    {
        for (float zoom : {minBoardZoom, 1.0f, maxBoardZoom})
        {
            const auto flat = makeBoardCamera(aspect, mesh, world, {CameraMode::BehindGlass, zoom, {}});
            const auto external = makeBoardCamera(aspect, mesh, world, {CameraMode::TiltBoard, zoom, {}});
            for (const auto& camera : {flat, external})
            {
                const auto center = project(camera, ball);
                expect(near(center.x, 0) && near(center.y, 0) && center.z > 0 && center.z < 1,
                       "ball centered in neutral glass and in tilt-board mode");
            }
            expect(flat.board == glm::mat4(1) && external.board != glm::mat4(1),
                   "only tilt-board rotates the geometry");
            expectNear({{flat.eye.x, ball.x}, {flat.eye.y, ball.y}}, "neutral glass looks straight down");
            const glm::vec3 target = glm::vec3(external.board * glm::vec4(ball, 1));
            expect(near(external.eye.x, target.x) && near(external.eye.y, target.y) &&
                       external.eye.z > target.z,
                   "tilt-board looks down the world Z axis through the ball");

            const auto screenCenter = unprojectNear(flat, {0, 0});
            const auto glassCorner = unprojectNear(flat, {1, -1});
            expect(near(screenCenter.x, ball.x) && near(screenCenter.y, ball.y) &&
                       near(screenCenter.z, boardGlassHeight(mesh)) &&
                       screenCenter.z > level.layout.wallHeight && screenCenter.z > 2 * ballRadius,
                   "the aperture is centered over the ball on the shared glass plane");
            for (float angle : {glm::radians(15.0f), glm::radians(30.0f)})
            {
                const auto lean =
                    makeBoardCamera(aspect, mesh, world, {CameraMode::BehindGlass, zoom, {angle, angle}});
                const auto opposite =
                    makeBoardCamera(aspect, mesh, world, {CameraMode::BehindGlass, zoom, {-angle, -angle}});
                expect(lean.board == glm::mat4(1), "physical tilt leaves the floor parallel to the screen");
                const auto eye = lean.eye - screenCenter;
                expectNear({{std::atan2(-eye.x, eye.z), angle}, {std::atan2(-eye.y, eye.z), angle}},
                           "both physical angles are reproduced without scaling");
                expect(glm::length(lean.skyOffset) > .01f &&
                           glm::length(lean.skyOffset + opposite.skyOffset) < .0001f &&
                           flat.skyOffset == glm::vec2(0) && external.skyOffset == glm::vec2(0),
                       "sky parallax follows physical tilt in the glass view and is stationary in the "
                       "external view");
                const auto pinned = project(lean, glassCorner);
                expectNear({{pinned.x, 1}, {pinned.y, -1}, {pinned.z, 0}},
                           "tilt preserves the fixed glass aperture in Vulkan clip space");

                const auto topOfWall = project(lean, {glm::vec2(ball), level.layout.wallHeight});
                const auto floor = project(lean, {glm::vec2(ball), 0});
                const auto center = project(lean, ball);
                const auto reverse = project(opposite, ball);
                expect(floor.x < center.x && center.x < topOfWall.x && floor.y > center.y &&
                           center.y > topOfWall.y,
                       "deeper surfaces move farther across the viewport");
                expect(near(center.x, -reverse.x) && near(center.y, -reverse.y) && center.z > 0 &&
                           center.z < 1,
                       "reversing physical tilt reverses the ball's screen displacement");
                expect(project(lean, ball + glm::vec3(0, 1, 0)).y < center.y, "board north stays up");
            }
        }
    }
}

void roomLightChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    // Room light direction must stay anchored to the room when the device tilts in BehindGlass mode.
    const auto neutralGlass = makeBoardCamera(1, mesh, world, {CameraMode::BehindGlass, 1, {}});
    const auto neutralTilt = makeBoardCamera(1, mesh, world, {CameraMode::TiltBoard, 1, {}});
    expect(near(glm::length(neutralGlass.lightDirection), 1.0f) &&
               glm::distance(neutralGlass.lightDirection, neutralTilt.lightDirection) < 1e-4f,
           "neutral glass and tilt-board share the same room light direction");
    const glm::vec3 vertical(0, 0, 1);
    expect(glm::distance(neutralGlass.roomUp, vertical) < 1e-4f &&
               glm::distance(neutralTilt.roomUp, vertical) < 1e-4f,
           "ambient light is vertical in a level room");
    for (glm::vec2 tilt : {glm::vec2(glm::radians(25.0f), 0), glm::vec2(0, glm::radians(-20.0f)),
                           glm::vec2(glm::radians(18.0f), glm::radians(-14.0f))})
    {
        WorldFrame tilted = world;
        tilted.tiltRadians = tilt;
        const auto glass = makeBoardCamera(1, mesh, tilted, {CameraMode::BehindGlass, 1, tilt});
        const auto tiltBoard = makeBoardCamera(1, mesh, tilted, {CameraMode::TiltBoard, 1, tilt});
        const glm::vec3 expectedDeviceLight =
            glm::vec3(glm::inverse(tiltBoard.board) * glm::vec4(tiltBoard.lightDirection, 0));
        expect(glm::distance(glass.lightDirection, expectedDeviceLight) < 1e-4f,
               "BehindGlass light direction matches the inverse device tilt in room space");
        expectNear({{glm::dot(glass.lightDirection, glass.lightUp),
                     glm::dot(tiltBoard.lightDirection, tiltBoard.lightUp)}},
                   "BehindGlass lightUp preserves the light-to-up angle under any device tilt");
        expect(glm::distance(tiltBoard.roomUp, vertical) < 1e-4f &&
                   glm::distance(glm::mat3(tiltBoard.board) * glass.roomUp, vertical) < 1e-4f,
               "ambient light stays upright in the room for both cameras");
        const auto physical = makeBoardCamera(1, mesh, world, {CameraMode::BehindGlass, 1.9f, tilt});
        expect(glm::distance(physical.roomUp, glass.roomUp) < 1e-4f,
               "glass fill follows the physical device tilt independently of zoom and simulated tilt");
    }
}

void mirroredTiltChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    WorldFrame centered = world;
    centered.ball.position.y = 0;
    constexpr float pitch = glm::radians(30.0f);
    const auto forward = makeBoardCamera(0.45f, mesh, centered, {CameraMode::BehindGlass, 1.25f, {0, pitch}});
    const auto backward =
        makeBoardCamera(0.45f, mesh, centered, {CameraMode::BehindGlass, 1.25f, {0, -pitch}});
    for (float z : {0.0f, level.layout.wallHeight})
    {
        const auto farWall = project(forward, {centered.ball.position.x, level.layout.halfSize.y, z});
        const auto nearWall = project(backward, {centered.ball.position.x, -level.layout.halfSize.y, z});
        expectNear({{farWall.x, nearWall.x}, {farWall.y, -nearWall.y}, {farWall.z, nearWall.z}},
                   "opposite pitch mirrors the north and south walls at both heights");
    }

    for (float angle : {glm::radians(10.0f), glm::radians(30.0f)})
    {
        centered.tiltRadians = {0, angle};
        const auto forwardTilt = makeBoardCamera(1.78f, mesh, centered, {CameraMode::TiltBoard, 1, {}});
        centered.tiltRadians = {0, -angle};
        const auto backwardTilt = makeBoardCamera(1.78f, mesh, centered, {CameraMode::TiltBoard, 1, {}});
        for (float height : {0.0f, level.layout.wallHeight})
        {
            const auto farWall =
                project(forwardTilt, {centered.ball.position.x, level.layout.halfSize.y, height});
            const auto nearWall =
                project(backwardTilt, {centered.ball.position.x, -level.layout.halfSize.y, height});
            expectNear({{farWall.x, nearWall.x}, {farWall.y, -nearWall.y}, {farWall.z, nearWall.z}},
                       "equal and opposite board pitch gives mirrored wall projections");
        }
    }
}

void hillClearanceChecks()
{
    auto hill = makePrototypeLevel();
    hill.physics.terrain.relief = TerrainSettings::maxRelief;
    hill.layout.wallHeight = 1.25f;
    const BoardMesh tallMesh(hill);
    float summit = -std::numeric_limits<float>::infinity();
    for (const auto& triangle : tallMesh.triangles())
        if (triangle.surface == BoardSurface::Floor)
            for (const auto index : triangle.vertices)
                summit = std::max(summit, tallMesh.vertices()[index].z);
    expectNear({{boardGlassHeight(tallMesh),
                 std::max(hill.layout.wallHeight + ballRadius, summit + 3.f * ballRadius)}},
               "Glass clears a ball on a start hill at the highest terrain elevation");

    hill.layout.wallHeight = .42f;
    const BoardMesh hillMesh(hill);
    WorldFrame closeUp;
    closeUp.ball.position = {0, 0, ballRadius};
    closeUp.tiltRadians = {0, -glm::radians(60.f)};
    const auto tilted = makeBoardCamera(1.f, hillMesh, closeUp, {CameraMode::TiltBoard, 15.f, {}});
    for (float y : {-1.f, 1.f})
    {
        const auto edge = glm::inverse(tilted.board) * glm::vec4(unprojectNear(tilted, {0, y}), 1);
        expect(edge.z > summit, "Tilt camera near plane clears the combined hill and relief");
    }
}

void tallWallChecks()
{
    const LevelDefinition level{};
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    auto tall = level;
    tall.layout.wallHeight = 6 * ballRadius; // Three ball diameters.
    const BoardMesh tallMesh(tall);
    const auto tallBoard =
        makeBoardCamera(0.45f, tallMesh, world, {CameraMode::BehindGlass, 1.9f, {0.52f, -0.52f}});
    expect(unprojectNear(tallBoard, {0, 0}).z > tall.layout.wallHeight &&
               project(tallBoard, {glm::vec2(ball), tall.layout.wallHeight}).z > 0,
           "the entire tall wall fits below the glass at maximum zoom");
    const auto nearEdgeOn =
        makeBoardCamera(0.45f, tallMesh, world, {CameraMode::BehindGlass, 1.9f, {1.55f, 1.55f}});
    const auto projected = project(nearEdgeOn, ball);
    expect(std::isfinite(projected.x) && std::isfinite(projected.y) && projected.z > 0 && projected.z < 1,
           "near edge-on sensor input still yields a valid camera");
}

void bounceViewChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    auto airborne = world;
    airborne.ball.position.z = level.layout.wallHeight + .6f;
    const BoardView tiltedGlass{CameraMode::BehindGlass, 1.9f, {0, .5f}};
    const auto beforeBounce = makeBoardCamera(.45f, mesh, world, tiltedGlass);
    const auto duringBounce = makeBoardCamera(.45f, mesh, airborne, tiltedGlass);
    const auto ballTop = project(duringBounce, airborne.ball.position + glm::vec3(0, 0, ballRadius));
    const auto floorBefore = project(beforeBounce, {glm::vec2(ball), 0});
    const auto floorDuring = project(duringBounce, {glm::vec2(ball), 0});
    expect(ballTop.z > 0 && ballTop.z < 1 && near(floorBefore.x, floorDuring.x) &&
               near(floorBefore.y, floorDuring.y),
           "high bounce stays visible without shifting the glass projection on the floor");
}

void hopShadowChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    auto hop = world;
    hop.tiltRadians = {};
    for (const auto mode : {CameraMode::BehindGlass, CameraMode::TiltBoard})
    {
        hop.ball.position = ball;
        hop.riseAboveSupport = 0;
        const auto grounded = makeBoardCamera(.47f, mesh, hop, {mode, 1.25f, {}});
        hop.riseAboveSupport = ballRadius;
        hop.ball.position.z += hop.riseAboveSupport;
        const auto lifted = makeBoardCamera(.47f, mesh, hop, {mode, 1.25f, {}});
        const glm::vec3 floorPoint = {ball.x + 1, ball.y, 0};
        const auto light = lifted.lightDirection;
        const glm::vec3 shadowShift = -glm::vec3(glm::vec2(light) / light.z, 0) * hop.riseAboveSupport;
        const auto shadowTravel = project(lifted, floorPoint + shadowShift) - project(grounded, floorPoint);
        expect(glm::distance(project(grounded, floorPoint), project(lifted, floorPoint)) < .0001f &&
                   std::abs(shadowTravel.x) * 540.f > 15.f,
               "a one-radius hop keeps the floor fixed and moves the shadow visibly at phone resolution");
    }
}

void uphillWallChecks()
{
    const auto level = makePrototypeLevel();
    const BoardMesh mesh(level);
    WorldFrame againstBoard;
    againstBoard.ball.position = {0, level.layout.halfSize.y - 2.f, ballRadius};
    againstBoard.tiltRadians = {0, -glm::radians(60.f)};
    const auto uphillView = makeBoardCamera(1.3f, mesh, againstBoard, {CameraMode::TiltBoard, 1.9f, {}});
    const auto wallFace = project(uphillView, {0, level.layout.halfSize.y, 1.48f});
    expect(wallFace.z > 0 && wallFace.z < 1 && std::abs(wallFace.y) < 1,
           "full tilt and closest zoom preserve the nearby uphill wall in the visible frame");
}

void zoomDistanceChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    const auto far = makeBoardCamera(1, mesh, world, {CameraMode::BehindGlass, .65f, {}});
    const auto close = makeBoardCamera(1, mesh, world, {CameraMode::BehindGlass, 1.9f, {}});
    const float farSize = project(far, ball + glm::vec3(1, 0, 0)).x;
    const float closeSize = project(close, ball + glm::vec3(1, 0, 0)).x;
    expect(close.eye.z < far.eye.z && near(closeSize / farSize, 1.9f / .65f),
           "zoom changes viewing distance and preserves the neutral framing scale");
}

void ballFramingChecks()
{
    const LevelDefinition level{};
    const BoardMesh mesh(level);
    const auto world = tiltedWorld();
    const auto ball = world.ball.position;
    auto larger = level;
    larger.layout.halfSize *= 2;
    larger.layout.spawn *= 2;
    auto withShaft = larger;
    withShaft.layout.areas.push_back(circularPit(glm::vec2(ball), .8f));
    const BoardMesh largerMesh(larger), shaftMesh(withShaft);
    for (auto cameraMode : {CameraMode::BehindGlass, CameraMode::TiltBoard})
    {
        const auto base = makeBoardCamera(.45f, mesh, world, {cameraMode, 1.25f, {}});
        const auto expanded = makeBoardCamera(.45f, largerMesh, world, {cameraMode, 1.25f, {}});
        expect(base.viewProjection == expanded.viewProjection,
               "level dimensions must not change ball framing");
        auto live = world;
        live.ball.position.z = lavaHeight + ballRadius;
        const BoardView view{cameraMode, 1.25f, {.2f, -.1f}};
        const auto atContact = makeBoardCamera(.45f, largerMesh, live, view);
        expect(atContact.viewProjection == makeBoardCamera(.45f, shaftMesh, live, view).viewProjection,
               "a shaft does not change the camera while the ball is alive");
        if (cameraMode == CameraMode::TiltBoard)
            expect(glm::length(glm::vec2(project(atContact, live.ball.position))) < .0001f,
                   "the live ball stays centered even below the mouth of the shaft");
        live.fall = Fall{live.ball.position};
        live.ball.position += glm::vec3(1.0f, -.6f, -1.0f);
        expect(atContact.viewProjection == makeBoardCamera(.45f, shaftMesh, live, view).viewProjection,
               "the camera remains at the 3D contact pose as the lost ball sinks");
    }
}
} // namespace vt::checks

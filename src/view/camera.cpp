#include "view/camera.h"
#include "board/mesh.h"
#include "view/lava_light.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <glm/trigonometric.hpp>

namespace vt
{
namespace
{
// Fixed room light, expressed in room space, towards the light.
const glm::vec3 roomLightDirection = glm::normalize(glm::vec3(-0.45f, 0.55f, 0.82f));

// The far plane lies this far under the board, in metres.
constexpr float depthUnderBoard = 40;

glm::mat4 tiltMatrix(glm::vec2 tilt)
{
    if (!std::isfinite(tilt.x) || !std::isfinite(tilt.y))
        return glm::mat4(1);
    const float angle = glm::length(tilt);
    if (!(angle > 1e-6f))
        return glm::mat4(1);
    const glm::vec2 downhill = tilt / angle;
    return glm::rotate(glm::mat4(1), angle, glm::vec3(-downhill.y, downhill.x, 0));
}

// The highest point of the board, or this far above the highest floor.
float boardTop(const BoardMesh& mesh, float clearanceAboveFloor = 0.f)
{
    return std::max(mesh.wallHeight(), mesh.floorRange().high + clearanceAboveFloor);
}

BoardCamera makeGlassCamera(float aspect, const BoardMesh& mesh, glm::vec2 focus, glm::vec2 tilt,
                            float distance, float tanHalfFov, float ballTop)
{
    // Screen coordinates share the board's axes. Put the glass above the highest visible surface.
    const float glassHeight = boardGlassHeight(mesh);
    const glm::vec3 screen(focus, glassHeight);
    const float neutralEyeDistance = std::max(distance - (glassHeight - ballRadius), 1.0f);
    const glm::vec2 halfScreen = neutralEyeDistance * tanHalfFov * glm::vec2(aspect, 1);

    // The two calibrated angles describe slopes against the screen normal. Recover their common
    // direction, limiting the view only near edge-on where this approximation becomes unstable.
    constexpr float maxViewingAngle = glm::radians(60.0f);
    if (!std::isfinite(tilt.x) || !std::isfinite(tilt.y))
        tilt = glm::vec2(0);
    glm::vec2 slope = -glm::tan(glm::clamp(tilt, glm::vec2(-maxViewingAngle), glm::vec2(maxViewingAngle)));
    slope /= std::max(1.0f, glm::length(slope) / std::tan(maxViewingAngle));
    const glm::vec3 eyeOffset = glm::normalize(glm::vec3(slope, 1)) * neutralEyeDistance;

    BoardCamera camera;
    camera.skyOffset = .12f * slope;
    camera.eye = screen + eyeOffset;
    constexpr float clearance = .08f;
    camera.eye.z = std::max(camera.eye.z, ballTop + 2 * clearance);
    const float apertureDistance = camera.eye.z - screen.z;
    const float nearPlane = std::min(apertureDistance, camera.eye.z - ballTop - clearance);
    // Shift depth clipping for a high bounce while projecting through the fixed screen rectangle.
    const float nearScale = nearPlane / apertureDistance;
    const glm::vec2 minimum = (-halfScreen - glm::vec2(eyeOffset)) * nearScale;
    const glm::vec2 maximum = (halfScreen - glm::vec2(eyeOffset)) * nearScale;
    auto projection = glm::frustumRH_ZO(minimum.x, maximum.x, minimum.y, maximum.y, nearPlane,
                                        camera.eye.z + depthUnderBoard);
    // Flip the complete projected Y coordinate, including the off-axis component.
    projection[1][1] *= -1;
    projection[2][1] *= -1;
    camera.viewProjection = projection * glm::translate(glm::mat4(1), -camera.eye);
    // The device tilts in the room while the room light stays fixed; express the light in device space.
    const glm::mat3 roomToDevice = glm::transpose(glm::mat3(tiltMatrix(tilt)));
    camera.lightDirection = glm::normalize(roomToDevice * roomLightDirection);
    camera.lightUp = glm::normalize(roomToDevice * glm::vec3(0, 1, 0));
    camera.roomUp = roomToDevice * glm::vec3(0, 0, 1);
    return camera;
}
} // namespace

HeatColumn makeHeatColumn(glm::vec2 tiltRadians)
{
    const auto up = glm::transpose(glm::mat3(tiltMatrix(tiltRadians))) * glm::vec3(0, 0, 1);
    return {up * 1.2f, .9f};
}

glm::vec4 heatBounds(const glm::mat4& boardToClip, const HeatSource& source, HeatColumn column)
{
    // The convex hull of the actual outline bounds and their lifted, expanded copy covers every section.
    glm::vec2 lo(1), hi(-1);
    for (const float z : {source.minimumZ, source.mouth.z, source.mouth.z + column.rise.z})
    {
        const bool top = z > source.mouth.z;
        const auto shift = top ? glm::vec2(column.rise) : glm::vec2(0);
        const float spread = top ? column.spread : 0.f;
        for (float x : {source.low.x - spread, source.high.x + spread})
            for (float y : {source.low.y - spread, source.high.y + spread})
            {
                const auto clip = boardToClip * glm::vec4(glm::vec2(x, y) + shift, z, 1);
                if (!(clip.w > 0))
                    return {-1, -1, 1, 1};
                const auto point = glm::vec2(clip) / clip.w;
                lo = glm::min(lo, point);
                hi = glm::max(hi, point);
            }
    }
    return glm::clamp(glm::vec4(lo, hi), -1.f, 1.f);
}

float boardGlassHeight(const BoardMesh& mesh)
{
    return boardTop(mesh, 2.f * ballRadius) + ballRadius;
}

float defaultBoardZoom(float width, float height)
{
    return width < height ? 1.25f : 1.0f;
}

CameraMode resolveCamera(CameraChoice choice, bool builtInMotion, DisplayLocation display)
{
    return choice == CameraChoice::BehindGlass ||
                   (choice == CameraChoice::Auto && builtInMotion && display == DisplayLocation::BuiltIn)
               ? CameraMode::BehindGlass
               : CameraMode::TiltBoard;
}

BoardCamera makeBoardCamera(float aspect, const BoardMesh& mesh, const WorldFrame& world, BoardView view)
{
    constexpr float verticalFov = glm::radians(40.0f);
    const float tanHalfFov = std::tan(verticalFov * 0.5f);
    // At neutral and unit zoom, the ball spans about 8% of the viewport's shorter side.
    constexpr float ballFraction = .08f;
    const float halfHeight = ballRadius / (ballFraction * view.zoom * std::min(aspect, 1.0f));
    const float distance = halfHeight / tanHalfFov;
    const glm::vec3 focus = world.fall ? world.fall->origin : world.ball.position;
    if (view.mode == CameraMode::BehindGlass)
    {
        return makeGlassCamera(aspect, mesh, glm::vec2(focus), view.viewingTilt, distance, tanHalfFov,
                               focus.z + ballRadius);
    }

    BoardCamera camera;
    camera.board = tiltMatrix(world.tiltRadians);
    camera.lightDirection = roomLightDirection;
    // Track XY during flight, keeping the ground scale stable as the ball rises toward the viewer.
    glm::vec3 targetOnBoard = focus;
    if (!world.fall)
        targetOnBoard.z -= world.riseAboveSupport;
    const glm::vec3 target = glm::vec3(camera.board * glm::vec4(targetOnBoard, 1));
    constexpr float nearPlane = .10f;
    // At close zoom keep the whole near rectangle above the board, even on the uphill side.
    const glm::vec3 verticalInBoard{camera.board[0].z, camera.board[1].z, camera.board[2].z};
    const float nearTilt =
        nearPlane * tanHalfFov * glm::dot(glm::abs(glm::vec2(verticalInBoard)), glm::vec2(aspect, 1));
    const float minDistance =
        nearPlane + (boardTop(mesh) - targetOnBoard.z + nearTilt + .01f) / verticalInBoard.z;
    const float ballClearance = glm::dot(verticalInBoard, focus - targetOnBoard) + ballRadius + nearPlane;
    const float eyeDistance = std::max({distance, minDistance, ballClearance});
    camera.eye = target + glm::vec3(0, 0, eyeDistance);
    auto projection = glm::perspectiveRH_ZO(verticalFov, aspect, nearPlane, eyeDistance + depthUnderBoard);
    projection[1][1] *= -1;
    camera.viewProjection = projection * glm::lookAtRH(camera.eye, target, {0, 1, 0});
    return camera;
}
} // namespace vt

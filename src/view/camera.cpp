#include "view/camera.h"
#include "board/mesh.h"
#include "shared/board_constants.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/gtc/constants.hpp>
#include <limits>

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

// Of the hills and cups that objects bring into the floor.
HeightRange objectHeights(const BoardObjects& objects)
{
    HeightRange result;
    for (const auto& object : objects)
        if (const auto& shape = object->seat().shape)
        {
            const auto heights = shape->heights();
            result = {std::min(result.low, heights.low), std::max(result.high, heights.high)};
        }
    return result;
}

struct BoardEnvelope
{
    glm::vec2 halfSize;
    float wallHeight;
    const BoardObjects& objects;
    const TerrainSettings& terrain;
};

BoardEnvelope envelopeOf(const LevelLayout& layout, const TerrainSettings& terrain)
{
    return {layout.halfSize, layout.wallHeight, layout.objects, terrain};
}

BoardEnvelope envelopeOf(const BoardMesh& mesh)
{
    return {mesh.halfSize(), mesh.wallHeight(), mesh.objects(), mesh.terrain()};
}

float boardTop(const BoardEnvelope& board, float clearanceAboveFloor = 0.f)
{
    // The start hill is added to the local terrain, which may already be at its peak.
    const float highestFloor = board.terrain.amplitude() + objectHeights(board.objects).high;
    return std::max(board.wallHeight, highestFloor + clearanceAboveFloor);
}

BoardCamera makeGlassCamera(float aspect, const BoardEnvelope& board, glm::vec2 focus, glm::vec2 tilt,
                            float distance, float tanHalfFov, float ballTop)
{
    // Screen coordinates share the board's axes. Put the glass above the highest visible surface.
    const float glassHeight = boardTop(board, 2.f * ballRadius) + ballRadius;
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

SkyMotion makeSkyMotion(float seconds, float aspect)
{
    if (!std::isfinite(seconds) || seconds < 0.f || !std::isfinite(aspect) || aspect <= 0.f)
        return {{1, 0}, 0.f, 0.f, {}, {}};
    constexpr float turn = 15.f * 60.f; // Seconds for a full circle of the galaxy.
    const float angle = glm::two_pi<float>() * (std::fmod(seconds, turn) / turn);
    // Both noise samplers are periodic after 100 drift units.
    constexpr float driftUnit = 320.f; // Seconds.
    SkyMotion sky{
        {std::cos(angle), std::sin(angle)}, std::fmod(seconds, 100 * driftUnit) / driftUnit, 0.f, {}, {}};

    // One meteor per interval, after a random delay. Derive the sequence from
    // elapsed time, without affecting the level RNG or simulation. All in seconds.
    constexpr float interval = 32.f, shortestDelay = 2.f, delayRange = 12.f;
    constexpr double flight = 1.6;
    constexpr double cycle = double(interval) * 4294967296.0;
    const double time = std::fmod(double(seconds), cycle);
    const auto slot = static_cast<std::uint32_t>(time / interval);
    // The fixed seed puts the first trail in the upper right at ~6 s in renderer checks.
    std::uint32_t seed = 85u + slot * 2654435769u;
    auto sample = [&seed]()
    {
        seed = seed * 1664525u + 1013904223u;
        return float(seed >> 8) / 16777216.f;
    };
    const float age =
        float((time - double(interval) * slot - (shortestDelay + delayRange * sample())) / flight);
    if (age <= 0.f || age >= 1.f)
        return sky;

    const glm::vec2 midpoint{(sample() - .5f) * .52f * aspect, (sample() - .5f) * .66f};
    const float sign = sample() > .5f ? -1.f : 1.f;
    sky.meteorDirection = glm::normalize(glm::vec2(sign, .28f + .55f * sample()));
    sky.meteorHead = midpoint + (age - .5f) * .46f * std::min(aspect, 1.f) * sky.meteorDirection;
    sky.meteorLight = glm::smoothstep(0.f, .18f, age) * (1.f - glm::smoothstep(.55f, 1.f, age));
    return sky;
}

ShadowProjection shadowProjectionFor(const BoardCamera& camera, const BoardEnvelope& board,
                                     const WorldFrame& world)
{
    // Bound the receivers in XY as seen from the light. Keep the full arena in depth:
    // a caster outside the camera projects to the same light XY as its shadow.
    const auto lightView = glm::lookAtRH(glm::vec3(0), -camera.lightDirection, camera.lightUp);
    const float bottom = std::min(lavaHeight, objectHeights(board.objects).low - board.terrain.amplitude());
    const float top = std::max(boardTop(board), world.ball.position.z + ballRadius);
    const float radius = glm::length(glm::vec3(board.halfSize + boardWallThickness, std::max(top, -bottom)));
    const auto projection = [&](glm::vec2 center, float halfSpan)
    {
        const float step = 2.f * halfSpan / shadowSize;
        center = glm::round(center / step) * step;
        const auto ortho = glm::orthoRH_ZO(center.x - halfSpan, center.x + halfSpan, center.y - halfSpan,
                                           center.y + halfSpan, -radius, radius);
        // XY in the projected normal is divided by halfSpan. Depth spans the full diameter.
        return ShadowProjection{ortho * lightView, step, halfSpan * step / (2.f * radius)};
    };

    // Intersect the four perspective rays with both faces of the board's height range.
    // This also handles the off-axis frustum of the glass camera.
    const auto toBoard = glm::inverse(glm::dmat4(camera.viewProjection) * glm::dmat4(camera.board));
    const auto toLight = glm::dmat3(lightView) * glm::dmat3(camera.board);
    const auto eye = glm::transpose(glm::dmat3(camera.board)) * glm::dvec3(camera.eye);
    glm::dvec2 low(std::numeric_limits<double>::max()), high(-low);
    for (double x : {-1., 1.})
        for (double y : {-1., 1.})
        {
            const auto far = toBoard * glm::dvec4(x, y, 1, 1);
            const auto ray = glm::dvec3(far) - eye * far.w;
            if (ray.z >= 0)
                return projection({},
                                  radius / gpu::shadowFadeStart); // A corner looks past the board horizon.
            for (float z : {bottom, top})
            {
                const glm::dvec2 point(toLight * (eye + ray * ((z - eye.z) / ray.z)));
                low = glm::min(low, point);
                high = glm::max(high, point);
            }
        }

    // Leave room for the filter footprint, normal bias and rounding to the texel grid.
    constexpr float margin = 4;
    // Keep the same direct light for nearby secondary sources when they leave the viewport.
    constexpr float bounceReach = (1 + gpu::floorLightSpread) * gpu::floorLightReach * ballRadius;
    const float halfSpan = (.5f * float(std::max(high.x - low.x, high.y - low.y)) + bounceReach) /
                           gpu::shadowFadeStart * shadowSize / (shadowSize - 2 * margin);
    if (halfSpan >= radius)
        return projection({}, radius / gpu::shadowFadeStart);
    return projection(glm::vec2((high + low) * .5), halfSpan);
}

HeatColumn makeHeatColumn(glm::vec2 tiltRadians)
{
    const auto up = glm::transpose(glm::mat3(tiltMatrix(tiltRadians))) * glm::vec3(0, 0, 1);
    return {up * 1.2f, .9f};
}

glm::vec4 heatBounds(const glm::mat4& boardToClip, glm::vec3 mouth, float radius, HeatColumn column)
{
    // The convex hull of the three squares covers every intermediate cross section.
    glm::vec2 lo(1), hi(-1);
    for (const auto ring : {glm::vec4(glm::vec2(mouth), lavaHeight, radius), glm::vec4(mouth, radius),
                            glm::vec4(mouth + column.rise, radius + column.spread)})
        for (float x : {-ring.w, ring.w})
            for (float y : {-ring.w, ring.w})
            {
                const auto clip = boardToClip * glm::vec4(ring.x + x, ring.y + y, ring.z, 1);
                if (clip.w <= 0)
                    return {-1, -1, 1, 1};
                const auto point = glm::vec2(clip) / clip.w;
                lo = glm::min(lo, point);
                hi = glm::max(hi, point);
            }
    return glm::clamp(glm::vec4(lo, hi), -1.f, 1.f);
}

float boardGlassHeight(const LevelLayout& layout, const TerrainSettings& terrain)
{
    return boardTop(envelopeOf(layout, terrain), 2.f * ballRadius) + ballRadius;
}

float boardGlassHeight(const BoardMesh& mesh)
{
    return boardTop(envelopeOf(mesh), 2.f * ballRadius) + ballRadius;
}

ShadowProjection makeShadowProjection(const BoardCamera& camera, const LevelLayout& layout,
                                      const TerrainSettings& terrain, const WorldFrame& world)
{
    return shadowProjectionFor(camera, envelopeOf(layout, terrain), world);
}

ShadowProjection makeShadowProjection(const BoardCamera& camera, const BoardMesh& mesh,
                                      const WorldFrame& world)
{
    return shadowProjectionFor(camera, envelopeOf(mesh), world);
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

namespace
{
BoardCamera boardCameraFor(float aspect, const BoardEnvelope& board, const WorldFrame& world, BoardView view)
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
        return makeGlassCamera(aspect, board, glm::vec2(focus), view.viewingTilt, distance, tanHalfFov,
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
        nearPlane + (boardTop(board) - targetOnBoard.z + nearTilt + .01f) / verticalInBoard.z;
    const float ballClearance = glm::dot(verticalInBoard, focus - targetOnBoard) + ballRadius + nearPlane;
    const float eyeDistance = std::max({distance, minDistance, ballClearance});
    camera.eye = target + glm::vec3(0, 0, eyeDistance);
    auto projection = glm::perspectiveRH_ZO(verticalFov, aspect, nearPlane, eyeDistance + depthUnderBoard);
    projection[1][1] *= -1;
    camera.viewProjection = projection * glm::lookAtRH(camera.eye, target, {0, 1, 0});
    return camera;
}
} // namespace

BoardCamera makeBoardCamera(float aspect, const LevelLayout& layout, const TerrainSettings& terrain,
                            const WorldFrame& world, BoardView view)
{
    return boardCameraFor(aspect, envelopeOf(layout, terrain), world, view);
}

BoardCamera makeBoardCamera(float aspect, const BoardMesh& mesh, const WorldFrame& world, BoardView view)
{
    return boardCameraFor(aspect, envelopeOf(mesh), world, view);
}
} // namespace vt

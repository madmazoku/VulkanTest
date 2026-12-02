#include "board_camera.h"
#include <algorithm>
#include <cmath>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>

namespace vt
{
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

BoardCamera makeBoardCamera(float aspect, const LevelDefinition& level, const WorldFrame& world,
                            BoardView view)
{
    constexpr float verticalFov = glm::radians(40.0f);
    const glm::vec2 initialExtent = level.halfSize + glm::abs(level.start) + glm::vec2(0.62f);
    const float halfHeight = std::max(initialExtent.y, initialExtent.x / aspect) / view.zoom;
    const float distance = halfHeight / std::tan(verticalFov * 0.5f);
    auto projection = glm::perspectiveRH_ZO(verticalFov, aspect, 0.5f, distance + 40.0f);
    BoardCamera camera;
    glm::mat4 viewMatrix;
    if (view.mode == CameraMode::BehindGlass)
    {
        // Lowering the right/far edge places the viewer left/near in screen coordinates.
        // Bound the angle radially so diagonals have the same limit as a single axis.
        const float angle = glm::length(view.viewingTilt);
        glm::vec2 slope(0);
        if (angle > 1e-5f)
            slope = -view.viewingTilt / angle * std::tan(std::min(angle, glm::radians(32.0f))) * 0.8f;
        camera.eye = world.ball.position + glm::vec3(slope * distance, distance);
        // Keep axes parallel to the screen. Shift the frustum so the center ray meets the ball.
        projection[2][0] = -projection[0][0] * slope.x;
        projection[2][1] = -projection[1][1] * slope.y;
        viewMatrix = glm::translate(glm::mat4(1), -camera.eye);
    }
    else
    {
        const float angle = glm::length(world.tiltRadians);
        if (angle > 1e-6f)
        {
            const glm::vec2 downhill = world.tiltRadians / angle;
            camera.board = glm::rotate(glm::mat4(1), angle, glm::vec3(-downhill.y, downhill.x, 0));
        }
        const glm::vec3 target = glm::vec3(camera.board * glm::vec4(world.ball.position, 1));
        camera.eye = target + glm::normalize(glm::vec3(0, -0.28f, 1)) * distance;
        viewMatrix = glm::lookAtRH(camera.eye, target, {0, 1, 0});
    }
    // Vulkan's viewport Y direction applies to the asymmetric projection's offset as well.
    projection[1][1] *= -1;
    projection[2][1] *= -1;
    camera.viewProjection = projection * viewMatrix;
    return camera;
}
} // namespace vt

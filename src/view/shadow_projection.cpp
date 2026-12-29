#include "view/shadow_projection.h"
#include "board/mesh.h"
#include "shared/board_constants.h"
#include <algorithm>
#include <glm/common.hpp>
#include <glm/ext/matrix_clip_space.hpp>
#include <glm/ext/matrix_transform.hpp>
#include <glm/geometric.hpp>
#include <glm/matrix.hpp>
#include <limits>

namespace vt
{
ShadowProjection makeShadowProjection(const BoardCamera& camera, const BoardMesh& mesh,
                                      const WorldFrame& world)
{
    // Bound the receivers in XY as seen from the light. Keep the full arena in depth:
    // a caster outside the camera projects to the same light XY as its shadow.
    const auto lightView = glm::lookAtRH(glm::vec3(0), -camera.lightDirection, camera.lightUp);
    const auto floor = mesh.floorRange();
    const float bottom = std::min(lavaHeight, floor.low);
    const float top = std::max({mesh.wallHeight(), floor.high, world.ball.position.z + ballRadius});
    const float radius = glm::length(glm::vec3(mesh.halfSize() + boardWallThickness, std::max(top, -bottom)));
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
} // namespace vt

#include "board/hole_mesh.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/gtc/constants.hpp>

namespace vt
{
namespace
{
constexpr float throatDepth = 3.0f;

void shaftSegment(MeshBuilder& mesh, glm::vec2 a, glm::vec2 b, glm::vec2 hole)
{
    const glm::vec2 narrowA = glm::mix(hole, a, throatScale);
    const glm::vec2 narrowB = glm::mix(hole, b, throatScale);
    mesh.triangle(BoardSurface::Lava, {hole, lavaHeight}, {narrowA, lavaHeight}, {narrowB, lavaHeight});
    glm::vec3 previousA(a, 0), previousB(b, 0);
    constexpr int lipBands = 8;
    for (int i = 1; i <= lipBands; ++i)
    {
        const float angle = glm::half_pi<float>() * float(i) / lipBands;
        const float scale = i == lipBands ? throatScale : 1.f - (1.f - throatScale) * std::sin(angle);
        const float z = i == lipBands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
        const glm::vec3 nextA(glm::mix(hole, a, scale), z), nextB(glm::mix(hole, b, scale), z);
        mesh.quad(BoardSurface::Hole, previousA, previousB, nextB, nextA);
        previousA = nextA;
        previousB = nextB;
    }
    mesh.quad(BoardSurface::Hole, {narrowA, -holeBevelDepth}, {narrowB, -holeBevelDepth},
              {narrowB, -throatDepth}, {narrowA, -throatDepth});
}
} // namespace

void buildHole(MeshBuilder& mesh, glm::vec2 center, std::span<const glm::vec2> boundary)
{
    for (std::size_t i = 0; i < boundary.size(); ++i)
        shaftSegment(mesh, boundary[i], boundary[(i + 1) % boundary.size()], center);
}
} // namespace vt

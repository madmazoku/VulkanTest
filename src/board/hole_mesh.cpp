#include "board/hole_mesh.h"
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>
#include <glm/gtc/constants.hpp>

namespace vt
{
namespace
{
constexpr float throatDepth = 3.0f;

// How every point of the cut moves when the edge of the pit is set back by one metre. Crossings with the
// grid share the move of both corners of their side, so the walls stay parallel to it and never fold.
std::vector<glm::vec2> inwardOffsets(const FloorCut& cut)
{
    const auto count = cut.sides.size() - 1, points = cut.boundary.size();
    std::vector<glm::vec2> normals;
    for (std::size_t i = 0; i < count; ++i)
        normals.push_back(inwardNormal(cut.boundary[cut.sides[i]], cut.boundary[cut.sides[i + 1] % points]));
    std::vector<glm::vec2> offsets;
    offsets.reserve(points);
    for (std::size_t i = 0; i < count; ++i)
    {
        const auto first = cut.boundary[cut.sides[i]], last = cut.boundary[cut.sides[i + 1] % points];
        const auto firstOffset = cornerOffset(normals[(i + count - 1) % count], normals[i]),
                   lastOffset = cornerOffset(normals[i], normals[(i + 1) % count]);
        for (auto k = cut.sides[i]; k < cut.sides[i + 1]; ++k)
        {
            const float share = glm::distance(first, cut.boundary[k]) / glm::distance(first, last);
            offsets.push_back(glm::mix(firstOffset, lastOffset, share));
        }
    }
    return offsets;
}

// The lip goes down in a quarter of an ellipse, then the shaft falls straight.
void buildShaft(MeshBuilder& mesh, SurfaceStyle style, const FloorCut& cut)
{
    const auto offsets = inwardOffsets(cut);
    const auto at = [&](std::size_t i, float inset, float z)
    { return glm::vec3(cut.boundary[i] + inset * offsets[i], z); };
    constexpr int lipBands = 8;
    for (std::size_t i = 0; i < cut.boundary.size(); ++i)
    {
        const auto next = (i + 1) % cut.boundary.size();
        float inset = 0, z = 0;
        for (int band = 1; band <= lipBands; ++band)
        {
            const float angle = glm::half_pi<float>() * float(band) / lipBands;
            const float lowerInset = band == lipBands ? throatInset : throatInset * std::sin(angle);
            const float lowerZ =
                band == lipBands ? -holeBevelDepth : -holeBevelDepth * (1.f - std::cos(angle));
            mesh.quad(style, at(i, inset, z), at(next, inset, z), at(next, lowerInset, lowerZ),
                      at(i, lowerInset, lowerZ));
            inset = lowerInset;
            z = lowerZ;
        }
        mesh.quad(style, at(i, inset, z), at(next, inset, z), at(next, inset, -throatDepth),
                  at(i, inset, -throatDepth));
    }
}
} // namespace

void buildHole(MeshBuilder& mesh, const Pit& pit, const FloorCut& cut)
{
    buildShaft(mesh, {BoardSurface::Hole, pit.material}, cut);
    // The walls of the shaft reach below the lava and hide everything around it. The ball does not
    // touch this surface, so its shape needs no more than the bounds of the pit.
    const auto low = pit.low + throatInset, high = pit.high - throatInset;
    mesh.quad({BoardSurface::Lava, pit.material}, {low, lavaHeight}, {high.x, low.y, lavaHeight},
              {high, lavaHeight}, {low.x, high.y, lavaHeight});
}
} // namespace vt

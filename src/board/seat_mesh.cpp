#include "board/seat_mesh.h"
#include "board/terrain_relief.h"
#include <algorithm>
#include <cmath>
#include <glm/common.hpp>
#include <glm/geometric.hpp>

namespace vt
{
void buildSeat(MeshBuilder& mesh, const FloorSeat& seat, const FloorCut& cut)
{
    const auto& directions = cut.directions;
    const auto& boundary = cut.boundary;
    const auto& chords = cut.chords;
    const auto sides = directions.size();
    std::vector<glm::vec3> inner(sides, glm::vec3(seat.center, seat.rise())), outer(sides);
    const auto course = [&](float r, float lift)
    {
        for (std::size_t i = 0; i < sides; ++i)
            outer[i] = {seat.center + directions[i] * (seat.radius * r), lift};
        for (std::size_t i = 0; i < sides; ++i)
        {
            const auto next = (i + 1) % sides;
            if (inner[i] == inner[next])
                mesh.triangle(BoardSurface::Floor, inner[i], outer[i], outer[next]);
            else
                mesh.quad(BoardSurface::Floor, inner[i], outer[i], outer[next], inner[next]);
        }
        inner.swap(outer);
    };
    // A flat slab needs no vertices inside its rim.
    if (seat.shape)
        for (float r : seat.shape->rings())
            course(r, seat.rise());
    course(seat.rim, seat.rise());

    // Two short end spans preserve the shallow entry/exit of the quintic.
    // The middle spans have roughly the same pitch as the terrain.
    const int spans =
        std::max(1, int(std::round(apronMainSpan * FloorSeat::apronWidth * seat.radius / terrainSpacing)));
    for (int i = 0; i <= spans; ++i)
    {
        const float t = glm::mix(apronEndSpan, 1 - apronEndSpan, float(i) / spans);
        course(seat.rim + FloorSeat::apronWidth * t, seat.rise() * (1.f - smootherStep(t)));
    }
    // Zip each final trapezoid to its actual grid intersections.
    for (std::size_t i = 0; i < sides; ++i)
    {
        const auto a = inner[i], b = inner[(i + 1) % sides];
        const auto at = [&](std::size_t j) { return glm::vec3(boundary[j % boundary.size()], 0); };
        auto mid = chords[i];
        for (auto j = mid + 1; j <= chords[i + 1]; ++j)
            if (glm::distance(at(j), .5f * (a + b)) < glm::distance(at(mid), .5f * (a + b)))
                mid = j;
        mesh.triangle(BoardSurface::Floor, a, at(mid), b);
        for (auto j = chords[i]; j < chords[i + 1]; ++j)
            mesh.triangle(BoardSurface::Floor, j < mid ? a : b, at(j), at(j + 1));
    }
}
} // namespace vt

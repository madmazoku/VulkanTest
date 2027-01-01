#include "board/seat_mesh.h"
#include <cstddef>
#include <vector>

namespace vt
{
void buildSeat(MeshBuilder& mesh, const FloorSeat& seat, const FloorCut& cut)
{
    if (seat.mesh.faces.empty())
    {
        auto points = cut.boundary;
        fillPolygon(mesh, points);
        return;
    }
    const auto corners = seat.rim.outline.size();
    std::vector<glm::vec2> piece;
    for (const auto& face : seat.mesh.faces)
    {
        piece.clear();
        for (std::size_t k = 0; k < face.size(); ++k)
        {
            const std::size_t from = face[k], to = face[(k + 1) % face.size()];
            if (from >= corners)
                piece.push_back(seat.mesh.points[from - corners]);
            else if (to != (from + 1) % corners)
                piece.push_back(cut.boundary[cut.sides[from]]);
            else
                // A side of the rim has the same points as the floor behind it.
                piece.insert(piece.end(), cut.boundary.begin() + std::ptrdiff_t(cut.sides[from]),
                             cut.boundary.begin() + std::ptrdiff_t(cut.sides[from + 1]));
        }
        fillPolygon(mesh, piece);
    }
}
} // namespace vt

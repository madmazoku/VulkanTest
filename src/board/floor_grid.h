#pragma once

#include "board/mesh_builder.h"
#include <array>

namespace vt
{
// An opening made in the floor.
struct FloorCut
{
    std::vector<glm::vec2> boundary; // Corners of the contour and every crossing with the grid, in order.
    std::vector<std::size_t> sides;  // Where each side of the contour starts, then the boundary size.
};

// A terrain triangle is kept intact, lies inside a cut, or
// contains clockwise pieces of the cut boundary. The latter can enclose
// several separate pieces of floor (e.g. between two neighbouring pits).
struct FloorCell
{
    bool covered = false;
    std::vector<Segment2> edges;
};

// Covers a counterclockwise polygon of any shape. Uses up the points.
void fillPolygon(MeshBuilder& mesh, std::vector<glm::vec2>& points);

// The flat floor as a grid of cells, each split by its diagonal. Openings are cut first, then
// fill() covers what is left. Objects and pits join the floor at the vertices of their cuts.
class FloorGrid
{
  public:
    FloorGrid(std::vector<float> xs, std::vector<float> ys);
    // Cuts out a contour of any shape. Contours must not overlap and must cross at least one grid line.
    FloorCut cut(std::span<const glm::vec2> contour);
    void fill(MeshBuilder& mesh);

  private:
    std::array<FloorCell, 2>& at(std::size_t x, std::size_t y)
    {
        return cells_[y * (xs_.size() - 1) + x];
    }
    // Moves the whole contour by a fraction of a millimetre if a corner lies on a grid line or a diagonal.
    // A corner that only touches one would split just one side of an edge.
    std::vector<glm::vec2> moveOffLines(std::span<const glm::vec2> contour) const;
    bool offLines(glm::vec2 p) const;
    void coverInside(std::span<const glm::vec2> polygon);
    // Subdivides one chord exactly where it crosses the existing terrain grid.
    // Both sides of a seam use these very same floats as vertex keys.
    void segment(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut);
    // The steps of segment(). The points of the chord begin at start.
    // Appends a and the crossings with the grid lines, in order.
    void crossLines(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut) const;
    // Replaces crossings next to a corner of the grid by the corner itself.
    void mergeCorners(std::vector<glm::vec2>& cut, std::size_t start) const;
    // Splits the pieces at the terrain diagonals as well and hands them to their cells. The two
    // incident faces reuse exactly the same crossing as the rim.
    void crossDiagonals(glm::vec2 b, std::vector<glm::vec2>& cut, std::size_t start);

    std::vector<float> xs_, ys_; // Grid lines, ascending.
    std::vector<std::array<FloorCell, 2>> cells_;
};
} // namespace vt

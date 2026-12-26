#pragma once

#include "board/mesh_builder.h"

namespace vt
{
// An opening made in the floor.
struct FloorCut
{
    std::vector<glm::vec2> directions; // From the centre to the corners of the polygon, counterclockwise.
    std::vector<glm::vec2> boundary;   // Corners and every crossing with the grid, in the same order.
    std::vector<std::size_t> chords;   // Where each side starts in the boundary, then the boundary size.
};

// A terrain triangle is kept intact, lies inside a cut, or
// contains clockwise pieces of the cut boundary. The latter can enclose
// several separate pieces of floor (e.g. between two neighbouring pits).
struct FloorCell
{
    bool covered = false;
    std::vector<MazeSegment> edges;
};

// The flat floor as a grid of cells, each split by its diagonal. Openings are cut first, then
// fill() covers what is left. Objects and pits join the floor at the vertices of their cuts.
class FloorGrid
{
  public:
    FloorGrid(std::vector<float> xs, std::vector<float> ys);
    // Cuts out a regular polygon. The openings must not overlap.
    FloorCut cut(glm::vec2 center, float radius, int sides);
    void fill(MeshBuilder& mesh);

  private:
    std::array<FloorCell, 2>& at(std::size_t x, std::size_t y)
    {
        return cells_[y * (xs_.size() - 1) + x];
    }
    // Subdivides one chord exactly where it crosses the existing terrain grid.
    // Both sides of a seam use these very same floats as vertex keys.
    void segment(glm::vec2 a, glm::vec2 b, std::vector<glm::vec2>& cut);

    std::vector<float> xs_, ys_; // Grid lines, ascending.
    std::vector<std::array<FloorCell, 2>> cells_;
};
} // namespace vt

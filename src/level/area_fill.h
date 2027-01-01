#pragma once

#include "level/level_definition.h"
#include <array>
#include <functional>
#include <glm/vec2.hpp>
#include <glm/vec3.hpp>
#include <memory>
#include <span>
#include <vector>

namespace vt
{
// Height of the finished ground at a place, also where the floor is cut out.
using GroundHeight = std::function<float(glm::vec2)>;

// One contour of a footprint, cut out of the finished floor.
struct FilledPlace
{
    SurfaceLevel level;
    BoardSurface top;                 // What the level parts of the surface are made of.
    float height;                     // Of the level. The surface starts from the terrain moved by this much.
    std::vector<glm::vec3> rim;       // The edge of the terrain around the opening, counterclockwise.
    std::vector<std::size_t> corners; // Where the corners of the contour are in the rim, then its size.
    const GroundHeight& ground;
};

// A smooth piece of a surface, seen from the side its triangles run counterclockwise. Light shows
// a sharp edge between two pieces.
struct SurfacePatch
{
    BoardSurface surface;
    bool joinsFloor = false; // Goes on from the floor and other such pieces without a crease.
    std::vector<std::array<glm::vec3, 3>> triangles;

    void quad(glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
    {
        triangles.push_back({a, b, c});
        triangles.push_back({a, c, d});
    }
};

// A straight line where lava glows through its crust.
struct LavaCrack
{
    glm::vec3 a, b;
};

// What a material puts into an opening of the floor.
struct AreaSurface
{
    std::vector<SurfacePatch> patches;
    std::vector<LavaCrack> cracks;
    // Where the edge of the surface ends above or below the rim, at the start and the end of every piece
    // between two points of the rim. The board closes the rest with an upright face.
    std::vector<std::array<float, 2>> edge;
    float highest = 0; // Where a ball can come to rest.
};

// What a material makes of an area. It takes the contour someone has drawn, decides which part of it to
// take up on the terrain, and builds a surface of any shape there. An open shaft with lava and a
// group of columns are two results of the same rule. The rest of the board knows only the results.
// The same area always gives the same result.
class AreaFill
{
  public:
    virtual ~AreaFill() = default;
    // The contours really taken up, counterclockwise, inside the drawn one and apart from each other.
    // The floor is cut along them. The rest of the area looks as if it were not there.
    virtual std::vector<std::vector<glm::vec2>> footprint(std::span<const glm::vec2> contour) const = 0;
    // The surface in one of these contours. Its edge runs above or below the points of the rim.
    virtual AreaSurface surface(const FilledPlace& place) const = 0;
    // How far the places where a ball can come to rest lie from the terrain moved to the level.
    virtual HeightRange heights() const = 0;
    // Whether the terrain rolls over the edge of a pit before the opening begins, see board/fillet.h.
    virtual bool roundsEdge() const
    {
        return false;
    }
};

// What the upright faces of a surface are.
inline BoardSurface sideSurface(SurfaceLevel level)
{
    return level == SurfaceLevel::Pit ? BoardSurface::Hole : BoardSurface::InnerWall;
}

// What the level parts of a surface are.
inline BoardSurface topSurface(const SurfaceMaterial& material)
{
    if (material.molten)
        return BoardSurface::Lava;
    return material.level == SurfaceLevel::Pit     ? BoardSurface::Hole
           : material.level == SurfaceLevel::Floor ? BoardSurface::Floor
                                                   : BoardSurface::WallTop;
}

// Adds the lava at the bottom of a pit with a net of cracks. The plane covers the bounds of the rim. The ball
// does not touch it, so its shape matters only as far as the walls around it hide the rest.
void addLava(AreaSurface& surface, const FilledPlace& place);

// Regular hexagonal columns of one lattice that covers the whole board. A column stands wherever it fits
// into the area completely. Every column has a flat top at a height of its own, near the terrain moved to
// the level of the area.
struct CellSpec
{
    float width = .6f;    // Between opposite sides.
    float unevenness = 0; // How far a top can be above or below the moved terrain.
};
std::shared_ptr<const AreaFill> cellFill(const CellSpec& spec);

// Basalt that fills its areas with such columns.
SurfaceMaterial columnBasalt(SurfaceLevel level, const CellSpec& cells);
} // namespace vt

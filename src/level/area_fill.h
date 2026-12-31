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
    std::vector<glm::vec3> rim;       // The edge of the floor around the opening, counterclockwise.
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

// What the material of a wall or a pit makes of an area. It takes the contour someone has drawn, decides
// which part of it to take up on the terrain, and builds a surface of any shape there. A round pit with a
// rounded lip and a group of columns are two results of the same rule. The rest of the board knows only the
// results. The same area always gives the same result.
class AreaFill
{
  public:
    virtual ~AreaFill() = default;
    // The contours really taken up, counterclockwise, inside the drawn one and apart from each other.
    // The floor is cut along them. The rest of the area looks as if it were not there.
    virtual std::vector<std::vector<glm::vec2>> footprint(std::span<const glm::vec2> contour) const = 0;
    // Closes the opening of one of these contours. Its edge must use the points of the rim.
    virtual std::vector<SurfacePatch> surface(const FilledPlace& place) const = 0;
    // The lowest and the highest place where a ball can come to rest. Above the terrain everywhere for
    // a wall and below it for a pit.
    virtual HeightRange heights() const = 0;
};

// The lava at the bottom of a pit, over the bounds of the rim moved inwards. The ball does not touch
// this surface, so its shape matters only as far as the walls around it hide the rest.
SurfacePatch lavaIn(const FilledPlace& place, float inset);

// Regular hexagonal columns of one lattice that covers the whole board. A column stands wherever it fits
// into the area completely. Every column has a flat top at a height of its own.
struct CellSpec
{
    float width = .6f;    // Between opposite sides.
    float height = 0;     // The middle height of the tops, the same everywhere on the board.
    float unevenness = 0; // How far a top can be above or below it.
};
std::shared_ptr<const AreaFill> cellFill(const CellSpec& spec);
} // namespace vt

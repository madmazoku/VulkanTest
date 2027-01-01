#pragma once

#include "board/mesh_builder.h"
#include "level/area_fill.h"
#include "level/area_outline.h"

namespace vt
{
// An area whose material builds a surface of its own, between cutting the floor and closing it again.
struct FilledArea
{
    AreaOutline outline;
    MeshOwner owner;
    std::vector<std::uint32_t> rim;   // Vertices of the floor around the opening. Set by buildFloor().
    std::vector<std::size_t> corners; // As in FilledPlace.
};

// The pits come first, as in pitsOf().
std::vector<FilledArea> filledAreas(const LevelLayout& level);

struct FilledSurface
{
    float highest = 0; // As in AreaSurface.
    std::vector<LavaCrack> cracks;
};

// Lets every material build its surface and joins it to the finished floor with upright faces. Smooth pieces
// share the vertices of the rim, all others have vertices of their own. Returns what else the materials
// know about every area.
std::vector<FilledSurface> buildFills(std::vector<glm::vec3>& vertices,
                                      std::vector<BoardMeshTriangle>& triangles,
                                      std::span<const FilledArea> fills, const LevelLayout& level,
                                      const GroundHeight& ground);
} // namespace vt

#pragma once

#include "board/mesh.h"
#include "view/altar_sites.h"
#include "view/board_vertex.h"
#include "view/garden_grid.h"
#include "view/lava_light.h"
#include <array>
#include <cstddef>
#include <memory>
#include <vector>

namespace vt
{
struct SurfaceBatch
{
    BoardSurface surface;
    BoardMaterial material;
    BoardDrawRange range;
};

// Everything drawn on a board that stays the same while its mesh does.
struct BoardDrawing
{
    explicit BoardDrawing(std::shared_ptr<const BoardMesh> source);
    std::shared_ptr<const BoardMesh> mesh;
    GardenGrid garden;
    AltarLayout altars;
    std::array<BoardDrawRange, static_cast<std::size_t>(BoardSurface::Count)> ranges{};
    std::vector<SurfaceBatch> batches;
    BoardDrawRange glow{};
    std::vector<BoardVertex> vertices;
    std::vector<HeatSource> heatSources;
};

// Indexed by BoardMesh vertex. The floor and rounded inner walls use smooth lighting normals.
std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh);
} // namespace vt

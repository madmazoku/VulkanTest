#pragma once

#include "board/mesh.h"
#include "view/altar_sites.h"
#include "view/board_vertex.h"
#include "view/garden_grid.h"
#include "view/lava_light.h"
#include <array>
#include <cstddef>
#include <memory>
#include <span>
#include <vector>

namespace vt
{
// How far from itself a wall or the ball reads the color of the floor.
inline constexpr float bounceReach = (1 + gpu::floorLightSpread) * gpu::floorLightReach * ballRadius;

struct SurfaceBatch
{
    BoardSurface surface;
    BoardMaterial material;
    bool nearAltar; // An altar may show on these triangles or light them.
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

  private:
    // The pictures are those of the altars.
    void addBodies(std::span<const FloorArea> pictures);
};

// Indexed by BoardMesh vertex. The floor and rounded inner walls use smooth lighting normals.
std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh);
} // namespace vt

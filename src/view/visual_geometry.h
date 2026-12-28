#pragma once

#include "board/mesh.h"
#include "shared/shader_interface.h"
#include "view/altar_sites.h"
#include <array>

namespace vt
{

// The shaders have room for this many. BoardDrawing refuses a board with more.
inline constexpr std::size_t maxDrawnCheckpoints = gpu::altarSiteCount - gpu::firstCheckpointSite;

struct BoardVertex
{
    glm::vec3 position;
    glm::vec3 normal;
    float opacity = 1; // Overlay opacity or ground coverage on an opaque wall profile.
    glm::vec2 materialPoint{0};
};

struct BoardDrawRange
{
    std::uint32_t first = 0, count = 0;
};
struct HeatSource
{
    glm::vec3 mouth;
    float radius;
};

// Static board-space bins. Each range addresses only the disks that can light that tile.
struct LavaLightGrid
{
    static constexpr int side = gpu::lavaLightSide;
    static constexpr float reach = 4.f; // In outer pit radii.
    std::array<glm::uvec2, side * side> ranges{};
    std::vector<gpu::LavaLightDisk> disks;

    LavaLightGrid(glm::vec2 halfSize, std::span<const HeatSource> sources);
};

// One entry per rotated patch. Zero width reserves a patch without planting it.
struct GardenGrid
{
    // Allow one pebble radius for the soil blend and one for a stone crossing its edge.
    static constexpr float gravelRadius = .14f;
    static constexpr float gravelMargin = 2 * gravelRadius;
    glm::vec4 transform;                  // Board offset XY and the scaled rotation's first column.
    glm::ivec4 bounds;                    // First cell and cell counts in the rotated grid.
    std::vector<gpu::GardenGroup> groups; // Board center, width and packed atlas/turn/density bits.

    explicit GardenGrid(const BoardMesh& mesh);
};

struct BoardDrawing
{
    explicit BoardDrawing(std::shared_ptr<const BoardMesh> source);
    std::shared_ptr<const BoardMesh> mesh;
    GardenGrid garden;
    AltarLayout altars;
    std::array<BoardDrawRange, static_cast<size_t>(BoardSurface::Count)> ranges{};
    BoardDrawRange glow{};
    std::vector<BoardVertex> vertices;
    std::vector<HeatSource> heatSources;
};

// Scale the clearance down when the glass is close to the beacon base.
float beaconHeight(float available, float progress);

// Indexed by BoardMesh vertex. The floor and rounded inner walls use smooth lighting normals.
std::vector<glm::vec3> floorShadingNormals(const BoardMesh& mesh);

// Appends surface light and upright translucent strips to the renderer's level buffer.
void appendLavaGlow(std::vector<BoardVertex>& vertices, std::span<const BoardHole> holes);

} // namespace vt

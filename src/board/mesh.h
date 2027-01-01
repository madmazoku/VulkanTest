#pragma once

#include "board/material_map.h"
#include "board/triangle_grid.h"
#include "level/pit.h"
#include <glm/vec4.hpp>
#include <span>
#include <vector>

namespace vt
{

// A body of an object at its place on the board.
struct PlacedBody
{
    ObjectBody body;
    std::uint32_t object = 0; // In LevelLayout::objects.
    glm::vec3 foot{0};
};

struct FilledArea;

class BoardMesh
{
  public:
    // The ball has no influence on the shape.
    BoardMesh(const LevelLayout& layout, const TerrainSettings& terrain);
    explicit BoardMesh(const LevelDefinition& level) : BoardMesh(level.layout, level.physics.terrain) {}
    std::span<const Segment2> wallOutline() const
    {
        return wallOutline_;
    }
    // A missing floor is distinct from a floor at zero elevation.
    std::optional<float> floorHeightAt(glm::vec2 position) const;
    // The pit at this point, and its local hazard surface rather than its highest point.
    std::optional<std::size_t> pitAt(glm::vec2 position) const;
    float pitLossHeight(glm::vec2 position) const;
    // Zero where there is no floor, for visual samples around the board.
    float floorHeight(glm::vec2 position) const;
    HeightRange floorRange() const
    {
        return floorRange_;
    }
    float wallClearance() const
    {
        return layout_.wallHeight - highestWallFloor_;
    }
    // A supported sphere with room around it, or no safe respawn position.
    std::optional<glm::vec3> respawnPosition(glm::vec2 position) const;
    glm::vec3 floorNormal(glm::vec2 p, std::span<const glm::vec3> normals) const;
    std::size_t firstWallVertex() const
    {
        return firstWallVertex_;
    }
    std::span<const glm::vec4> wallNormals() const
    {
        return wallNormals_;
    }
    glm::vec2 halfSize() const
    {
        return layout_.halfSize;
    }
    // The highest top of all walls.
    float wallHeight() const
    {
        return wallHeight_;
    }
    float maxTerrainSlope() const
    {
        return maxTerrainSlope_;
    }
    bool matches(const LevelLayout& layout, const TerrainSettings& terrain) const;

    std::span<const glm::vec3> vertices() const
    {
        return vertices_;
    }
    std::span<const BoardMeshTriangle> triangles() const
    {
        return triangles_;
    }
    const SurfaceMaterials& materials() const
    {
        return layout_.materials;
    }
    const TerrainSettings& terrain() const
    {
        return terrain_;
    }

    std::span<const Pit> pits() const
    {
        return pits_;
    }

    // The triangles of the mesh hold only the solid shape of a body, with the surface Body. Draw the other
    // one.
    std::span<const PlacedBody> bodies() const
    {
        return bodies_;
    }

    const BoardObjects& objects() const
    {
        return layout_.objects;
    }

    const MaterialMap& materialMap() const
    {
        return materialMap_;
    }
    std::optional<std::uint32_t> floorPatternSeed() const
    {
        return layout_.floorPatternSeed;
    }

    // The floor takes its material from the shared map and the objects, everything else from its triangles.
    BoardMaterial floorMaterialAt(glm::vec3 position) const;
    BoardMaterial materialAt(const BoardMeshTriangle& triangle, glm::vec3 position) const
    {
        return triangle.surface == BoardSurface::Floor ? floorMaterialAt(position) : triangle.material;
    }
    const SurfaceMaterial& properties(BoardMaterial material) const
    {
        return materialIn(layout_.materials, material);
    }
    // Broad phase only. Returns triangle indices whose bounds touch the swept sphere's AABB.
    std::vector<std::uint32_t> candidates(glm::vec3 start, glm::vec3 end, float radius) const
    {
        return grid_.candidates(start, end, radius);
    }

  private:
    void attachFilledAreas(std::span<const FilledArea> fills, const GroundHeight& ground);
    void attachWalls(std::span<const FilledArea> fills, const TriangleGrid& floorGrid,
                     const GroundHeight& ground);
    void measureFloorRange();
    void placeBodies(const GroundHeight& ground);

    LevelLayout layout_; // What the mesh was built from, together with the terrain.
    TerrainSettings terrain_;
    MaterialMap materialMap_;
    std::vector<Pit> pits_;
    std::vector<PlacedBody> bodies_;
    float wallHeight_;
    std::vector<const BoardObject*> altars_; // Owned by layout_.
    float maxTerrainSlope_ = 0;
    float highestWallFloor_ = 0;
    HeightRange floorRange_;
    std::vector<glm::vec3> vertices_;
    std::vector<BoardMeshTriangle> triangles_;
    std::size_t firstWallVertex_ = 0;
    std::vector<glm::vec4> wallNormals_; // Of the walls in one body with the frame. Starting at
                                         // firstWallVertex_, including the crown.
    std::vector<Segment2> wallOutline_;
    TriangleGrid grid_;
};

} // namespace vt

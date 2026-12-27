#pragma once

#include "board/floor_pattern.h"
#include "board/triangle_grid.h"
#include <span>
#include <vector>

namespace vt
{

BoardMaterial baseMaterial(BoardSurface surface);

class BoardMesh
{
  public:
    // The ball has no influence on the shape.
    BoardMesh(const LevelLayout& layout, const TerrainSettings& terrain);
    explicit BoardMesh(const LevelDefinition& level) : BoardMesh(level, level.terrain) {}
    std::span<const MazeSegment> wallOutline() const
    {
        return wallOutline_;
    }
    float floorHeight(glm::vec2 position) const;
    glm::vec3 floorNormal(glm::vec2 p, std::span<const glm::vec3> normals) const;
    std::span<const glm::vec4> wallNormals() const
    {
        return wallNormals_;
    }
    glm::vec2 halfSize() const
    {
        return layout_.halfSize;
    }
    float wallHeight() const
    {
        return layout_.wallHeight;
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
    std::span<const BoardMaterialRegion> materialRegions() const
    {
        return layout_.materialRegions;
    }

    std::span<const BoardHole> holes() const
    {
        return layout_.holes;
    }

    const BoardObjects& objects() const
    {
        return layout_.objects;
    }

    const FloorPattern& floorPattern() const
    {
        return floorPattern_;
    }
    std::optional<std::uint32_t> floorPatternSeed() const
    {
        return layout_.floorPatternSeed;
    }
    // Conservative clearance for an entire group of plants, including altar arrows.
    bool clearSmoothFloor(glm::vec2 center, float radius, float gravelMargin = 0) const;

    // Walls and holes have one material all over. On the floor later regions override earlier ones.
    BoardMaterial materialAt(BoardSurface surface, glm::vec3 position) const;
    const SurfaceMaterial& properties(BoardMaterial material) const
    {
        return layout_.materials[static_cast<std::size_t>(material)];
    }
    // Broad phase only. Returns triangle indices whose bounds touch the swept sphere's AABB.
    std::vector<std::uint32_t> candidates(glm::vec3 start, glm::vec3 end, float radius) const
    {
        return grid_.candidates(start, end, radius);
    }

  private:
    LevelLayout layout_; // What the mesh was built from, together with the terrain.
    TerrainSettings terrain_;
    FloorPattern floorPattern_;
    float maxTerrainSlope_ = 0;
    std::vector<glm::vec3> vertices_;
    std::vector<BoardMeshTriangle> triangles_;
    std::vector<glm::vec4> wallNormals_; // Tail of vertices_, including the crown.
    std::vector<MazeSegment> wallOutline_;
    TriangleGrid grid_;
};

} // namespace vt

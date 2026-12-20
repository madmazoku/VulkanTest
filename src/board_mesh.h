#pragma once

#include "floor_pattern.h"
#include <array>
#include <span>
#include <vector>

namespace vt
{

struct BoardMeshTriangle
{
    std::array<std::uint32_t, 3> vertices;
    glm::vec3 normal;
    BoardSurface surface;
    std::array<bool, 3> exposedEdges{}; // Open boundaries and convex creases for sphere sweeps.
};

glm::vec2 surfaceCoordinates(BoardSurface surface, glm::vec3 position);
BoardMaterial baseMaterial(BoardSurface surface);

class BoardMesh
{
  public:
    explicit BoardMesh(const LevelDefinition& level);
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
        return halfSize_;
    }
    float wallHeight() const
    {
        return wallHeight_;
    }
    float maxTerrainSlope() const
    {
        return maxTerrainSlope_;
    }
    bool matches(const LevelDefinition& level) const;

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
        return regions_;
    }

    std::span<const BoardHole> holes() const
    {
        return holes_;
    }

    const FloorPattern& floorPattern() const
    {
        return floorPattern_;
    }
    std::optional<std::uint32_t> floorPatternSeed() const
    {
        return floorPatternSeed_;
    }
    // Conservative clearance for a disk on uninterrupted smooth ground.
    bool clearSmoothFloor(glm::vec2 center, float radius, float gravelMargin = 0) const;

    // Later regions override earlier regions on the same surface.
    BoardMaterial materialAt(BoardSurface surface, glm::vec3 position) const;
    // Broad phase only. Returns triangle indices whose bounds touch the swept sphere's AABB.
    std::vector<std::uint32_t> candidates(glm::vec3 start, glm::vec3 end, float radius) const;

  private:
    struct Bounds
    {
        glm::vec3 minimum;
        glm::vec3 maximum;
    };

    glm::ivec2 cell(glm::vec2 point) const;
    std::size_t cellIndex(glm::ivec2 coordinates) const;

    const BoardMeshTriangle* floorTriangle(glm::vec2 p) const;
    std::vector<glm::vec4> wallNormals_; // Tail of vertices_, including the crown.
    void indexNewTriangles();
    void removeBuriedFloor(std::span<const MazeSegment> closedOutline);
    std::shared_ptr<const MazeLayout> maze_;
    std::vector<MazeSegment> wallOutline_;
    glm::vec2 halfSize_;
    float wallHeight_;
    TerrainSettings terrain_;
    glm::vec2 start_, goal_;
    float startHeight_, goalDepth_, startRadius_, goalRadius_;
    std::array<BoardCheckpoint, 2> checkpoints_;
    float maxTerrainSlope_ = 0;
    std::vector<BoardHole> holes_;
    std::array<BoardMaterialRegion, maxBoardMaterialRegions> regions_;
    std::optional<std::uint32_t> floorPatternSeed_;
    FloorPattern floorPattern_;
    std::vector<glm::vec3> vertices_;
    std::vector<BoardMeshTriangle> triangles_;
    std::vector<Bounds> bounds_;
    glm::ivec2 gridSize_{1};
    glm::vec2 gridHalfSize_{0};
    std::vector<std::vector<std::uint32_t>> grid_;
};

} // namespace vt

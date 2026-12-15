#pragma once

#include <cstddef>
#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace vt
{
class BoardMesh;

// A counter-clockwise polygon in board XY. The span is valid until the next update.
struct VisibilityFrame
{
    glm::vec2 origin;
    std::span<const glm::vec2> polygon;
};

class VisibilitySystem
{
  public:
    explicit VisibilitySystem(const BoardMesh& mesh);
    VisibilityFrame update(glm::vec2 origin);

  private:
    struct Vertex
    {
        glm::dvec2 point;
        std::size_t sector;
    };
    struct Edge
    {
        std::size_t a, b;
    };
    struct Direction
    {
        double angle;
        std::size_t vertex;
    };
    struct Sector
    {
        glm::dvec2 boundary, sample;
        double distance;
        std::size_t edge;
    };

    void buildSectors(glm::dvec2 origin);
    void findBlockers(glm::dvec2 origin);
    void buildPolygon(glm::dvec2 origin);

    glm::vec2 halfSize_;
    std::vector<Vertex> vertices_;
    std::vector<Edge> edges_;
    std::vector<Direction> directions_;
    std::vector<Sector> sectors_;
    std::vector<glm::vec2> polygon_;
    glm::vec2 lastOrigin_{0};
};
} // namespace vt

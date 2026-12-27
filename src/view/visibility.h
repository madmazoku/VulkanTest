#pragma once

#include "shared/shader_interface.h"
#include <cstddef>
#include <cstdint>
#include <glm/vec2.hpp>
#include <span>
#include <vector>

namespace vt
{
class BoardMesh;
struct MazeSegment;

// The renderer consumes an absolute clock, even across skipped frames.
// The green channel of the visibility texture holds 8 bits of logarithmic age.
struct FogClock
{
    static constexpr unsigned stepsPerHalfLife = gpu::fogStepsPerHalfLife;
    static constexpr unsigned expired = gpu::fogExpiredAge;
    void restart();
    void advance(double seconds, float halfLivesPerSecond);
    unsigned stepsSince(const FogClock& previous) const;
    bool sameAttempt(const FogClock& previous) const
    {
        return attempt_ == previous.attempt_;
    }
    bool instant() const
    {
        return instant_;
    }

  private:
    std::uint64_t attempt_ = 0;
    double steps_ = 0;
    bool instant_ = false;
};

// A counter-clockwise polygon in board XY. The span is valid until the next update.
struct VisibilityFrame
{
    glm::vec2 origin;
    std::span<const glm::vec2> polygon;
    FogClock clock;
};

class VisibilitySystem
{
  public:
    explicit VisibilitySystem(const BoardMesh& mesh);
    // Non-crossing wall contours clipped to the arena. The constructor copies their endpoints.
    VisibilitySystem(glm::vec2 halfSize, std::span<const MazeSegment> wallOutline);
    VisibilityFrame update(glm::vec2 origin, FogClock clock = {});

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

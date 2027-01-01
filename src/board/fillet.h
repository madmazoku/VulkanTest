#pragma once

#include "board/mesh_builder.h"
#include "level/area_fill.h"
#include "level/area_outline.h"
#include <array>
#include <glm/vec4.hpp>
#include <vector>

namespace vt
{
// The terrain is rounded where it ends at an upright face: it climbs to a wall and rolls over the edge
// of a pit. The walls and the fills of the pits only bring the upright faces.

// Builds the rounded edge of a pit from the rim inwards. Returns the edge of the terrain below it, point
// for point.
std::vector<glm::vec3> buildLip(MeshBuilder& mesh, SurfaceStyle style, const FilledPlace& place);

struct BankPoint
{
    glm::vec3 p;
    glm::vec4 normal; // Ideal profile normal, plus the weight of the floor tangent.
};

// A place on the crown of a wall and how far its profile goes outwards there for every metre.
struct WallEdge
{
    glm::vec2 crown, offset;
};

inline constexpr int bankSteps = 5;

// Sine and cosine of a step of a quarter turn. The last step is exact.
glm::vec2 quarterTurn(int step, int steps);

// A section of the ground at the foot of a wall. It ends early at the shaft of a pit.
struct BankSection
{
    BankPoint cut;                               // Below the first of the points where the ground is cut off.
    std::array<BankPoint, bankSteps + 1> points; // From the open floor to the face of the wall.
    float width, drop;  // The width, and how far the edge of a pit lowers the ground at the face.
    float highestFloor; // Highest unmodified terrain height sampled by this bank.
};

class WallBank
{
  public:
    // Height of the finished floor, also over the openings. Empty when it lies at zero.
    WallBank(const LevelLayout& level, const GroundHeight& floorHeight);

    BankSection section(const WallEdge& edge) const;
    // Whether a pit shapes the ground in front of a face.
    bool nearPit(const Segment2& face) const;
    // Sections close enough to follow the edge of a pit, including both ends.
    std::vector<BankSection> sectionsBetween(const WallEdge& first, const WallEdge& last) const;

  private:
    struct PitEdge
    {
        AreaOutline outline;
        float inset; // From the contour to the shaft.
    };
    struct Lip
    {
        float drop = 0;
        glm::vec3 normal{0, 0, 1};
    };

    float distanceToShaft(glm::vec2 p) const;
    float freeWidth(glm::vec2 face, glm::vec2 outward, float width) const;
    Lip lipAt(glm::vec2 p) const;

    glm::vec2 halfSize_;
    const GroundHeight& floorHeight_;
    std::vector<PitEdge> pits_;
};
} // namespace vt
